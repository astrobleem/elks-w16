/* Shared by the C dispatch bound and the assembly stub table. */
#if W16_SMALL
# if W16_RM_CLIP
#  define W16_API_SLOTS 399
# else
#  define W16_API_SLOTS 395
# endif
#elif W16_RM_CLIP
# define W16_API_SLOTS 432
#else
# define W16_API_SLOTS 428
#endif
