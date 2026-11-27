/* The CAS program's flash: FLASH_CAS_OFFSET (11 MB) to the end, 5 MB
 * (flash_layout.h). It replaces the SDK's generated region (cas/CMakeLists.txt). */
FLASH(rx) : ORIGIN = 0x10B00000, LENGTH = 5M
