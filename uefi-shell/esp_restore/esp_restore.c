#include <efi.h>
#include <efilib.h>

/* ESP partition starts at LBA 40, size 131072 sectors (64MB) */
#define ESP_START_LBA 40
#define ESP_SECTORS   131072

EFI_STATUS EFIAPI efi_main(EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *SystemTable)
{
    EFI_STATUS s;
    EFI_LOADED_IMAGE *LI;
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *FS;
    EFI_FILE_PROTOCOL *Root, *File;
    EFI_BLOCK_IO_PROTOCOL *Bio;
    EFI_HANDLE *Handles;
    UINTN Count, i;
    static UINT8 Buf[4096];
    UINTN Sz;
    EFI_LBA Lba;
    EFI_INPUT_KEY Key;
    UINTN SectorsPerRead = 8; /* 4KB at a time */

    InitializeLib(ImageHandle, SystemTable);
    Print(L"ESP Restore Tool\n");

    s = uefi_call_wrapper(BS->HandleProtocol, 3, ImageHandle,
                          &LoadedImageProtocol, (void**)&LI);
    if (EFI_ERROR(s)) { Print(L"LoadedImage: %r\n", s); goto wait; }

    s = uefi_call_wrapper(BS->HandleProtocol, 3, LI->DeviceHandle,
                          &FileSystemProtocol, (void**)&FS);
    if (EFI_ERROR(s)) { Print(L"FileSystem: %r\n", s); goto wait; }

    s = uefi_call_wrapper(FS->OpenVolume, 2, FS, &Root);
    if (EFI_ERROR(s)) { Print(L"OpenVolume: %r\n", s); goto wait; }

    s = uefi_call_wrapper(Root->Open, 5, Root, &File,
                          L"ESP.bin", EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR(s)) {
        Print(L"Open ESP.bin: %r\n", s);
        Print(L"Put ESP.bin on USB root!\n");
        goto wait;
    }
    Print(L"Opened ESP.bin\n");

    s = uefi_call_wrapper(BS->LocateHandleBuffer, 5, ByProtocol,
                          &BlockIoProtocol, NULL, &Count, &Handles);
    if (EFI_ERROR(s)) { Print(L"LocateHandleBuffer: %r\n", s); goto wait; }

    Bio = NULL;
    for (i = 0; i < Count; i++) {
        EFI_BLOCK_IO_PROTOCOL *B;
        s = uefi_call_wrapper(BS->HandleProtocol, 3, Handles[i],
                              &BlockIoProtocol, (void**)&B);
        if (EFI_ERROR(s)) continue;
        if (!B->Media->MediaPresent) continue;
        if (B->Media->RemovableMedia) continue;
        if (B->Media->LogicalPartition) continue;
        if (Bio == NULL || B->Media->LastBlock > Bio->Media->LastBlock)
            Bio = B;
    }
    uefi_call_wrapper(BS->FreePool, 1, Handles);

    if (!Bio) { Print(L"No eMMC found!\n"); goto wait; }

    Print(L"eMMC: %ld MB\n",
          MultU64x32(Bio->Media->LastBlock + 1, Bio->Media->BlockSize) / 1048576);
    Print(L"Will write ESP.bin to LBA %d-%d (64MB)\n",
          ESP_START_LBA, ESP_START_LBA + ESP_SECTORS - 1);
    Print(L"\nENTER=write, other=abort\n");

    uefi_call_wrapper(ST->ConIn->Reset, 2, ST->ConIn, FALSE);
    uefi_call_wrapper(BS->WaitForEvent, 3, 1, &ST->ConIn->WaitForKey, &i);
    uefi_call_wrapper(ST->ConIn->ReadKeyStroke, 2, ST->ConIn, &Key);
    if (Key.UnicodeChar != 0x000D) { Print(L"Aborted\n"); goto wait; }

    Print(L"Writing ESP");
    Lba = ESP_START_LBA;
    while (Lba < ESP_START_LBA + ESP_SECTORS) {
        Sz = 4096;
        s = uefi_call_wrapper(File->Read, 3, File, &Sz, Buf);
        if (EFI_ERROR(s) || Sz == 0) break;

        UINTN blocks = Sz / 512;
        if (Sz % 512) blocks++;
        if (Sz < 4096) {
            for (i = Sz; i < 4096; i++) Buf[i] = 0xFF;
        }

        s = uefi_call_wrapper(Bio->WriteBlocks, 5, Bio,
                              Bio->Media->MediaId, Lba, blocks * 512, Buf);
        if (EFI_ERROR(s)) {
            Print(L"\nWrite LBA %ld FAIL: %r\n", Lba, s);
            goto wait;
        }
        Lba += blocks;
        if (((Lba - ESP_START_LBA) % 2048) == 0)
            Print(L".");
    }

    uefi_call_wrapper(Bio->FlushBlocks, 1, Bio);
    uefi_call_wrapper(File->Close, 1, File);

    Print(L"\nDone! Written %ld sectors\n", Lba - ESP_START_LBA);

wait:
    Print(L"\nPress any key\n");
    uefi_call_wrapper(ST->ConIn->Reset, 2, ST->ConIn, FALSE);
    uefi_call_wrapper(BS->WaitForEvent, 3, 1, &ST->ConIn->WaitForKey, &i);
    uefi_call_wrapper(ST->ConIn->ReadKeyStroke, 2, ST->ConIn, &Key);
    return EFI_SUCCESS;
}
