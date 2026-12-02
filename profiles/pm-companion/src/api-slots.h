/* Shared by the C dispatch bound and the assembly stub table. */
#if W16_PM_FREECELL
#define W16_API_SLOTS 368
#elif W16_PM_TETRAVEX_USER || W16_PM_CARDS
#define W16_API_SLOTS 360
#else
#define W16_API_SLOTS 352
#endif
