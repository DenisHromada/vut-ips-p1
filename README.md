# IPS - Project 1 - Arena Alocator

This repository contains my implementation of a custom **arena allocator**, developed as a solution to the first project of the IPS/2022 course by Ing. [Ales Smrcka Ph.d.](https://www.fit.vut.cz/person/smrcka/.cs).

The project involves implementing core memory management functions: `mmalloc`, `mfree`, and `mrealloc`, similar to the standard `malloc`, `free`, and `realloc` functions in C. The implementation utilizes a best-fit allocation strategy and manages memory in fixed-size "arenas" obtained through `mmap`.

## Features

*   **Arena-based Memory Management:** Memory is organized into fixed-size "arenas" (allocated with `mmap`).
*   **Best-Fit Strategy:** Allocates memory by finding the smallest suitable free block.
*   **Block Splitting and Merging:** Optimizes memory usage by splitting large free blocks and merging adjacent free blocks to reduce fragmentation.

## Files

*   `mmal.h`: Declarations for `mmalloc`, `mfree`, `mrealloc`, and internal `Header`/`Arena` structures.
*   `mmal.c`: Core implementation of the memory allocator.
*   `test_mmal.c`: Test suite demonstrating allocator functionality.
*   `Makefile`: Build rules for the project.

## Build and Test

```bash
make
./test_mmal
```
