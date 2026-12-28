/* Shared by the C dispatch bound and the assembly stub table. */
#if W16_SELFLOAD
#define W16_API_SLOTS 480
#elif W16_RM_CLIP
#define W16_API_SLOTS 415
#else
#define W16_API_SLOTS 414
#endif
