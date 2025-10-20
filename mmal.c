// xkiszk00
/**
 * Implementace My MALloc
 * Demonstracni priklad pro 1. ukol IPS/2022
 * Ales Smrcka
 */

#include <thread.h>
#include "mmal.h"
#include <sys/mman.h> // mmap
#include <stdbool.h> // bool
#include <assert.h> // assert
#include <string.h> // memcpy

#ifdef NDEBUG
/**
 * The structure header encapsulates data of a single memory block.
 *   ---+------+----------------------------+---
 *      |Header|DDD not_free DDDDD...free...|
 *   ---+------+-----------------+----------+---
 *             |-- Header.asize -|
 *             |-- Header.size -------------|
 */
typedef struct header Header;
struct header {

    /**
     * Pointer to the next header. Cyclic list. If there is no other block,
     * points to itself.
     */
    Header *next;

    /// size of the block
    size_t size;

    /**
     * Size of block in bytes allocated for program. asize=0 means the block
     * is not used by a program.
     */
    size_t asize;
};

/**
 * The arena structure.
 *   /--- arena metadata
 *   |     /---- header of the first block
 *   v     v
 *   +-----+------+-----------------------------+
 *   |Arena|Header|.............................|
 *   +-----+------+-----------------------------+
 *
 *   |--------------- Arena.size ---------------|
 */
typedef struct arena Arena;
struct arena {

    /**
     * Pointer to the next arena. Single-linked list.
     */
    Arena *next;

    /// Arena size.
    size_t size;
};

#define PAGE_SIZE (128*1024)

#endif // NDEBUG

#define MIN_BLOCK_SIZE ( sizeof(Header) )
#define ENDOF_SIZE(x) ( ((char*)(x+1)) + x->size )

Arena *first_arena = NULL;

/**
 * Return size alligned to PAGE_SIZE
 */
static
size_t allign_page(size_t size)
{
    return ((size % PAGE_SIZE) ?
			((size / PAGE_SIZE) + 1) * PAGE_SIZE:
			size);
}

/**
 * Allocate a new arena using mmap.
 * @param req_size requested size in bytes. Should be alligned to PAGE_SIZE.
 * @return pointer to a new arena, if successfull. NULL if error.
 * @pre req_size > sizeof(Arena) + sizeof(Header)
 */

/**
 *   +-----+------------------------------------+
 *   |Arena|....................................|
 *   +-----+------------------------------------+
 *
 *   |--------------- Arena.size ---------------|
 */
static
Arena *arena_alloc(size_t req_size)
{
/* Arena has at least space for itself, 1 header + the requested space */
	size_t a_size = allign_page(sizeof(Arena) + sizeof(Header) + req_size);
	Arena *a1 = mmap(
						NULL,
						a_size,
						PROT_READ | PROT_WRITE | PROT_EXEC | PROT_NONE,
						MAP_PRIVATE | MAP_ANONYMOUS,
						-1,
						0
						);
	a1->size = a_size - sizeof(Arena);
	a1->next = NULL;
    return a1;
}

/**
 * Appends a new arena to the end of the arena list.
 * @param a     already allocated arena
 */
static
void arena_append(Arena *a)
{
	if (first_arena == NULL) {
		first_arena = a;
		return;
	}

	Arena *last_arena = first_arena;
	while (last_arena->next != NULL) {
		last_arena = last_arena->next;
	}
	last_arena->next = a;
}

/**
 * Header structure constructor (alone, not used block).
 * @param hdr       pointer to block metadata.
 * @param size      size of free block
 * @pre size > 0
 */
/**
 *   +-----+------+------------------------+----+
 *   | ... |Header|........................| ...|
 *   +-----+------+------------------------+----+
 *
 *                |-- Header.size ---------|
 */
static
void hdr_ctor(Header *hdr, size_t size)
{
	hdr->next = NULL;
	hdr->size = size;
	hdr->asize = 0;
}

/**
 * Checks if the given free block should be split in two separate blocks.
 * @param hdr       header of the free block
 * @param size      requested size of data
 * @return true if the block should be split
 * @pre hdr->asize == 0
 * @pre size > 0
 */
static
bool hdr_should_split(Header *hdr, size_t size)
{
	/* split if block is larger than req size + sizeof(Header) + MIN_BLOCK_SIZE */
	return (hdr->size >= (size + sizeof(Header) + MIN_BLOCK_SIZE));
}

/**
 * Splits one block in two.
 * @param hdr       pointer to header of the big block
 * @param req_size  requested size of data in the (left) block.
 * @return pointer to the new (right) block header.
 * @pre   (hdr->size >= req_size + 2*sizeof(Header))
 */
/**
 * Before:        |---- hdr->size ---------|
 *
 *    -----+------+------------------------+----
 *         |Header|........................|
 *    -----+------+------------------------+----
 *            \----hdr->next---------------^
 */
/**
 * After:         |- req_size -|
 *
 *    -----+------+------------+------+----+----
 *     ... |Header|............|Header|....|
 *    -----+------+------------+------+----+----
 *             \---next--------^  \--next--^
 */
static
Header *hdr_split(Header *hdr, size_t req_size)
{
	/* split condition has to be fulfilled */
	assert(hdr->size >= (req_size + sizeof(Header) + MIN_BLOCK_SIZE));

	/* size remaining for new block  */
	size_t new_blk_size = hdr->size - sizeof(Header) - req_size;
	hdr->size = req_size;

	/* init new block */
	Header *new_hdr = (Header*) (ENDOF_SIZE(hdr));
	new_hdr->asize = 0;
	new_hdr->size = new_blk_size;

	/* add new hdr to linked list */
	new_hdr->next = hdr->next;
	hdr->next = new_hdr;

    return new_hdr;
}

/**
 * Detect if two adjacent blocks could be merged.
 * @param left      left block
 * @param right     right block
 * @return true if two block are free and adjacent in the same arena.
 * @pre left->next == right
 * @pre left != right
 */
static
bool hdr_can_merge(Header *left, Header *right)
{
	/* merge preconditions */
	assert(left->next == right);
	//assert(left != right);
	if (left == right) {
		return false;
	}

	/* if both are free */
	if (left->asize == 0 && right->asize == 0) {
		/* if they are adjacent in memory */
		if (ENDOF_SIZE(left) == (char*)right) {
			return true;
		}
	}
    return false;
}

/**
 * Merge two adjacent free blocks.
 * @param left      left block
 * @param right     right block
 * @pre left->next == right
 * @pre left != right
 */
static
void hdr_merge(Header *left, Header *right)
{
	assert(left->next == right);
	assert(left != right);

	assert(right->asize == 0);

	left->next = right->next;
	left->size = left->size + sizeof(Header) + right->size;
}

/**
 * Finds the free block that fits best to the requested size.
 * @param size      requested size
 * @return pointer to the header of the block or NULL if no block is available.
 * @pre size > 0
 */
static
Header *best_fit(size_t size)
{
	if (first_arena == NULL) {
		return NULL;
	}

	Header *first_header = (Header*)(first_arena + 1);

	Header *best_header = NULL;

	Header *cur_header = first_header;
	/* search entire cyclic linked list */
	/* do...while in case there is only one header */
	do {
		/* find empty, large enough headers */
		/* that are either first found, or have smaller size than best found */
		if ((cur_header->asize == 0) && (cur_header->size > size) &&
				((best_header == NULL) || (cur_header->size < best_header->size))) {
			best_header = cur_header;
		}
		cur_header = cur_header->next;
	} while (cur_header != first_header);

    return best_header;
}

/**
 * Search the header which is the predecessor to the hdr. Note that if
 * @param hdr       successor of the search header
 * @return pointer to predecessor, hdr if there is just one header.
 * @pre first_arena != NULL
 * @post predecessor->next == hdr
 */
static
Header *hdr_get_prev(Header *hdr)
{
	/* its faster to start from first header, than to cycle the whole list */
	Header *first_header = (Header*)(first_arena + 1);
	Header *cur_header = first_header;
	/* search cyclic linked list */
	while (cur_header->next != hdr) {
		/* inf loop if the hdr is not in the linked list */
		cur_header = cur_header->next;
	}
	return cur_header;

}

/**
 * Allocate memory. Use best-fit search of available block.
 * @param size      requested size for program
 * @return pointer to allocated data or NULL if error or size = 0.
 */
void *mmalloc(size_t size)
{
	if (size == 0) {return NULL;}

	Header *desired_block = best_fit(size);
	if (desired_block == NULL) {
		/* no large enough block found, new arena necessary */
		Arena *new_arena = arena_alloc(size);
		arena_append(new_arena); // not sure where we use this linked list
		desired_block = (Header *)(new_arena + 1);

		hdr_ctor(desired_block, new_arena->size - sizeof(Header));

		/* create or append new block to linked list */
		if (first_arena->next == NULL) {
			/* if this is the first arena created */
			/* create cyclic a linked list */
			desired_block->next = desired_block;
		} else {
			/* any next arena created */

			Header *cur_first_header = (Header *)(first_arena + 1);
			Header *cur_last_header = hdr_get_prev(cur_first_header);
			cur_last_header->next = desired_block;
			desired_block->next = cur_first_header;
		}
	}

	/* large enough block found, can it be split? */
	if (hdr_should_split(desired_block, size)) {
		Header *header_b = hdr_split(desired_block, size);
	}

	/* mark block as allocated and return it */
	desired_block->asize = size;
    return desired_block + 1; /* after header */
}

/**
 * Free memory block.
 * @param ptr       pointer to previously allocated data
 * @pre ptr != NULL
 */
void mfree(void *ptr)
{
	if (ptr == NULL) {return;}
	Header *free_block = ((Header *)ptr)-1;
	free_block->asize = 0;
	if (hdr_can_merge(free_block, free_block->next)) {
		hdr_merge(free_block, free_block->next);
	}
	Header *prev_block = hdr_get_prev(free_block);
	if (hdr_can_merge(prev_block, free_block)) {
		hdr_merge(prev_block, free_block);
	}
}

/**
 * Reallocate previously allocated block.
 * @param ptr       pointer to previously allocated data
 * @param size      a new requested size. Size can be greater, equal, or less
 * then size of previously allocated block.
 * @return pointer to reallocated space or NULL if size equals to 0.
 * @post header_of(return pointer)->size == size
 */
void *mrealloc(void *ptr, size_t size)
{
	Header *old_hdr = (Header*)ptr;
	void *ret_ptr;
	/* should I check if the header is actually there? libc does.. */

	if (ptr == NULL) {
		return mmalloc(size);
	} else if (size == 0) {
		mfree(ptr);
		return NULL;
	}
	if (size < old_hdr->size) {
		/* new size fits in old block */
		old_hdr->asize = size;

		/* check if modified block can be split and merge right */
		if (hdr_should_split(old_hdr, size)) {
			Header *new_blk = hdr_split(old_hdr, size);
			if (hdr_can_merge(new_blk, new_blk->next)) {
				hdr_merge(new_blk, new_blk->next);
			}
		}
		return ptr;
	}

	/* so we need a new block */
	void *new_ptr = mmalloc(size);
	memcpy(new_ptr, ptr, old_hdr->size);
	/* data moved, get rid of old block */
	mfree(ptr);
	return new_ptr;
}
