/* The CAS program's flash: FLASH_CAS_OFFSET (11 MB) on, 5 MB less the
 * session's 128 KB at the end (flash_layout.h), so the program can't grow
 * into it. It replaces the SDK's generated region (CMakeLists.txt). */
FLASH(rx) : ORIGIN = 0x10B00000, LENGTH = 4992K
