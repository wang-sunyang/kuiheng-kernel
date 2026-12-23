/* SPDX-License-Identifier: MIT */
/* ============================================================
 *  夔衡 Kuiheng - 最小 UEFI 定义（Build 13）
 *
 *  只声明本 loader 真正用到的那部分 UEFI 规范结构：够用、无依赖、
 *  不引入 GNU-EFI 或 EDK2。所有结构体字段顺序严格按 UEFI 2.x 规范，
 *  因为固件是按固定偏移访问这些表的。
 *
 *  编译目标：x86_64 PE32+（-m64 -ffreestanding -mno-red-zone）
 * ============================================================ */
#ifndef KH_UEFI_EFI_H
#define KH_UEFI_EFI_H

typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;
typedef unsigned long long u64;
typedef signed   short     i16;
typedef unsigned long      efi_status;      /* UINTN */
typedef void              *efi_handle;
typedef unsigned short     char16;

#define EFIAPI __attribute__((ms_abi))
#define EFI_SUCCESS 0ULL
#define EFI_ERROR_BIT 0x8000000000000000ULL
#define EFI_BUFFER_TOO_SMALL (EFI_ERROR_BIT | 5ULL)
#define EFI_NOT_FOUND        (EFI_ERROR_BIT | 14ULL)

#define NULL_HANDLE ((efi_handle)0)

typedef struct {
    u32 Data1;
    u16 Data2;
    u16 Data3;
    u8  Data4[8];
} efi_guid;

typedef struct {
    u64 Signature;
    u32 Revision;
    u32 HeaderSize;
    u32 Crc32;
    u32 Reserved;
} efi_table_header;

/* ---------------- Simple Text Output ---------------- */
typedef struct efi_simple_text_output efi_simple_text_output;
struct efi_simple_text_output {
    efi_status (EFIAPI *Reset)(efi_simple_text_output *this, u8 extended, u8 mode);
    efi_status (EFIAPI *OutputString)(efi_simple_text_output *this, const char16 *str);
    efi_status (EFIAPI *TestString)(efi_simple_text_output *this, const char16 *str);
    efi_status (EFIAPI *QueryMode)(efi_simple_text_output *this, unsigned long mode, unsigned long *cols, unsigned long *rows);
    efi_status (EFIAPI *SetMode)(efi_simple_text_output *this, unsigned long mode);
    efi_status (EFIAPI *SetAttribute)(efi_simple_text_output *this, unsigned long attr);
    efi_status (EFIAPI *ClearScreen)(efi_simple_text_output *this);
    efi_status (EFIAPI *SetCursorPosition)(efi_simple_text_output *this, unsigned long col, unsigned long row);
    efi_status (EFIAPI *EnableCursor)(efi_simple_text_output *this, u8 enable);
    void *Mode;
};

/* ---------------- Boot Services ---------------- */
/* 只用到 GetMemoryMap / HandleProtocol / LocateHandleBuffer /
 * ExitBootServices / Stall / SetWatchdogTimer，但偏移必须逐个占位。 */
typedef struct {
    efi_table_header Hdr;
    void *RaiseTPL;
    void *RestoreTPL;
    void *AllocatePages;
    void *FreePages;
    efi_status (EFIAPI *GetMemoryMap)(unsigned long *map_size, void *map,
                                      unsigned long *map_key,
                                      unsigned long *desc_size, u32 *desc_version);
    void *AllocatePool;
    void *FreePool;
    void *CreateEvent;
    void *SetTimer;
    void *WaitForEvent;
    void *SignalEvent;
    void *CloseEvent;
    void *CheckEvent;
    void *InstallProtocolInterface;
    void *ReinstallProtocolInterface;
    void *UninstallProtocolInterface;
    efi_status (EFIAPI *HandleProtocol)(efi_handle handle, const efi_guid *guid, void **iface);
    void *Reserved;
    void *RegisterProtocolNotify;
    void *LocateHandle;
    void *LocateDevicePath;
    void *InstallConfigurationTable;
    void *LoadImage;
    void *StartImage;
    void *Exit;
    void *UnloadImage;
    efi_status (EFIAPI *ExitBootServices)(efi_handle image, unsigned long map_key);
    void *GetNextMonotonicCount;
    efi_status (EFIAPI *Stall)(unsigned long microseconds);
    efi_status (EFIAPI *SetWatchdogTimer)(unsigned long seconds, u64 code, unsigned long data_size, char16 *data);
    void *ConnectController;
    void *DisconnectController;
    void *OpenProtocol;
    void *CloseProtocol;
    void *OpenProtocolInformation;
    void *ProtocolsPerHandle;
    efi_status (EFIAPI *LocateHandleBuffer)(u32 search_type, const efi_guid *guid,
                                            void *search_key, unsigned long *count, efi_handle **buffer);
    void *LocateProtocol;
} efi_boot_services;

typedef struct {
    efi_table_header Hdr;
    char16 *FirmwareVendor;
    u32 FirmwareRevision;
    efi_handle ConsoleInHandle;
    void *ConIn;
    efi_handle ConsoleOutHandle;
    efi_simple_text_output *ConOut;
    efi_handle StandardErrorHandle;
    efi_simple_text_output *StdErr;
    void *RuntimeServices;
    efi_boot_services *BootServices;
    unsigned long NumberOfTableEntries;
    void *ConfigurationTable;
} efi_system_table;

/* ---------------- Graphics Output Protocol ---------------- */
typedef struct {
    u32 RedMask;
    u32 GreenMask;
    u32 BlueMask;
    u32 ReservedMask;
} efi_pixel_bitmask;

typedef struct {
    u32 Version;
    u32 HorizontalResolution;
    u32 VerticalResolution;
    u32 PixelFormat;          /* 0=RGB 1=BGR 2=BitMask 3=BltOnly */
    efi_pixel_bitmask PixelInformation;
    u32 PixelsPerScanLine;
} efi_gop_mode_info;

/* EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE：GOP->Mode 指向它，帧缓冲地址在这里 */
typedef struct {
    u32 MaxMode;
    u32 Mode;
    efi_gop_mode_info *Info;
    unsigned long SizeOfInfo;
    u64 FrameBufferBase;
    unsigned long FrameBufferSize;
} efi_gop_protocol_mode;

typedef struct efi_gop efi_gop;
struct efi_gop {
    efi_status (EFIAPI *QueryMode)(efi_gop *this, u32 mode, unsigned long *size, efi_gop_mode_info **info);
    efi_status (EFIAPI *SetMode)(efi_gop *this, u32 mode);
    efi_status (EFIAPI *Blt)(efi_gop *this, void *blt_buffer, u32 blt_operation,
                             unsigned long src_x, unsigned long src_y,
                             unsigned long dst_x, unsigned long dst_y,
                             unsigned long width, unsigned long height, unsigned long delta);
    efi_gop_protocol_mode *Mode;
};

/* ---------------- 内存描述符 ---------------- */
#define EFI_CONVENTIONAL_MEMORY     7
#define EFI_LOADER_CODE             1
#define EFI_LOADER_DATA             2
#define EFI_BOOT_SERVICES_CODE      3
#define EFI_BOOT_SERVICES_DATA      4
#define EFI_ACPI_MEMORY_NVS         10

typedef struct {
    u32 Type;
    u32 Pad;
    u64 PhysicalStart;
    u64 VirtualStart;
    u64 NumberOfPages;
    u64 Attribute;
} efi_memory_desc;

/* 常用 GUID */
static const efi_guid GOP_GUID = {
    0x9042A9DE, 0x23DC, 0x4A38,
    { 0x96, 0xFB, 0x7A, 0xDE, 0xD0, 0x80, 0x51, 0x6A }
};

#endif /* KH_UEFI_EFI_H */
