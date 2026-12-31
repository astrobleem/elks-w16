/* Shared by the C dispatch bound and the assembly stub table. */
#if W16_SMALL
# if W16_RM_CLIP
#  define W16_API_SLOTS 404
# else
#  define W16_API_SLOTS 400
# endif
#elif W16_RM_CLIP
# define W16_API_SLOTS 437
#else
# define W16_API_SLOTS 433
#endif
