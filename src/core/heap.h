#pragma once

// How the memory the app frees goes back to the system. Only glibc (most
// Linux systems) needs telling; elsewhere these do nothing.

// Makes every block over 128 KB go back as soon as it's freed: screenshots,
// audio, and what whisper and onnxruntime compute in. That's how glibc
// starts out, but freeing one big block makes it keep the later ones of up
// to that size for itself, and with a heap for each thread it then keeps
// more and more of them. Call once, before any thread exists.
void return_big_blocks();

// Gives back what smaller blocks left free, on every thread's heap. Meant
// for after something big is freed, like a model: glibc otherwise keeps
// most of it.
void return_free_memory();
