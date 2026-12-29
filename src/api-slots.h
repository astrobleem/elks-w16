/* Shared by the C dispatch bound and the assembly stub table. */
#if W16_SMALL
# if W16_RM_CLIP
#  define W16_API_SLOTS 396
# else
#  define W16_API_SLOTS 392
# endif
#elif W16_RM_CLIP
# define W16_API_SLOTS 429
#else
# define W16_API_SLOTS 425
#endif
