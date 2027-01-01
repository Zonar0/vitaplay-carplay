/* vita-elf-create needs a few KB between the end of the code and the next 64 KB boundary, where the
 * data starts. When the code happens to end just before it, the Makefile links again with this
 * padding, which pushes the end past the boundary. */
#ifdef RESERVE
__attribute__((used)) const char vitaplay_reserve[RESERVE] = {1};
#endif
typedef int vitaplay_reserve_unused;
