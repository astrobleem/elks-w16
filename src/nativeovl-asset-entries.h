/* Second native cold bank: resource bitmap, DIB, stretch and image edges. */
OVL_ENTRY(u_LoadBitmap, w16_asset_u_LoadBitmap, 0)
OVL_ENTRY(g_GetObject, w16_asset_g_GetObject, 0)
#if !W16_SMALL
OVL_ENTRY(g_SetBitmapDimension, w16_asset_g_SetBitmapDimension, 0)
#endif
OVL_ENTRY(g_CreateBitmapIndirect, w16_asset_g_CreateBitmapIndirect, 0)
#if !W16_SMALL
OVL_ENTRY(g_GetBitmapDimension, w16_asset_g_GetBitmapDimension, 0)
#endif
OVL_ENTRY(g_SetStretchBltMode, w16_asset_g_SetStretchBltMode, 0)
OVL_ENTRY(g_StretchBlt, w16_asset_g_StretchBlt, 0)
#if !W16_SMALL
OVL_ENTRY(g_SetDIBits, w16_asset_g_SetDIBits, 0)
OVL_ENTRY(g_GetDIBits, w16_asset_g_GetDIBits, 0)
OVL_ENTRY(g_CreateDIBitmap, w16_asset_g_CreateDIBitmap, 0)
OVL_ENTRY(g_SetDIBitsToDevice, w16_asset_g_SetDIBitsToDevice, 0)
#endif
OVL_ENTRY(g_GetBitmapBits, w16_asset_g_GetBitmapBits, 0)
OVL_ENTRY(g_SetBitmapBits, w16_asset_g_SetBitmapBits, 0)
#if !W16_SMALL
OVL_ENTRY(g_ExtFloodFill, w16_asset_g_ExtFloodFill, 0)
#endif
OVL_ENTRY(u_DrawIcon, w16_asset_u_DrawIcon, 0)
OVL_ENTRY(u_LoadIcon, w16_asset_u_LoadIcon, 0)
#if !W16_SMALL
OVL_ENTRY(u_LoadIconHandler, w16_asset_u_LoadIconHandler, 0)
#endif
OVL_ENTRY(u_CopyIcon, w16_asset_u_CopyIcon, 0)
#if !W16_SMALL
OVL_ENTRY(u_GetIconId, w16_asset_u_GetIconId, 0)
OVL_ENTRY(u_CreateCursorIconIndirect, w16_asset_u_CreateCursorIconIndirect, 0)
OVL_ENTRY(u_DumpIcon, w16_asset_u_DumpIcon, 0)
#endif
