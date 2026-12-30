/* Shared by the C dispatch bound and the assembly stub table. */
#if W16_SFX_BROKER
#define W16_SFX_SLOTS 3
#else
#define W16_SFX_SLOTS 0
#endif
#if W16_SMALL
# if W16_RM_CLIP
#  define W16_API_SLOTS (401 + W16_SFX_SLOTS)
# else
#  define W16_API_SLOTS (397 + W16_SFX_SLOTS)
# endif
#elif W16_RM_CLIP
# define W16_API_SLOTS (434 + W16_SFX_SLOTS)
#else
# define W16_API_SLOTS (430 + W16_SFX_SLOTS)
#endif
