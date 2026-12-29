/* Shared by the C dispatch bound and the assembly stub table. */
#if W16_SMALL
# if W16_RM_CLIP
#  define W16_API_SLOTS 397
# else
#  define W16_API_SLOTS 393
# endif
#elif W16_RM_CLIP
# define W16_API_SLOTS 430
#else
# define W16_API_SLOTS 426
#endif
