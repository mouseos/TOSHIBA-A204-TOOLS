#include <efi.h>
#include <efilib.h>

#define SECTORS_TO_WRITE 2048

EFI_STATUS EFIAPI efi_main(EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *SystemTable)
{
    EFI_STATUS s;
    EFI_LOADED_IMAGE *LI;
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *FS;
    EFI_FILE_PROTOCOL *Root, *File;
    EFI_BLOCK_IO_PROTOCOL *Bio;
    EFI_HANDLE *Handles;
    UINTN Count, i;
    static UINT8 Buf[512];
    UINTN Sz;
    EFI_LBA Lba;
    EFI_INPUT_KEY Key;

    InitializeLib(ImageHandle, SystemTable);
    Print(L"GPT Restore v3\n");

    s = uefi_call_wrapper(BS->HandleProtocol, 3, ImageHandle,
                          &LoadedImageProtocol, (void**)&LI);
    if (EFI_ERROR(s)) { Print(L"LoadedImage: %r\n", s); goto wait; }

    s = uefi_call_wrapper(BS->HandleProtocol, 3, LI->DeviceHandle,
                          &FileSystemProtocol, (void**)&FS);
    if (EFI_ERROR(s)) { Print(L"FileSystem: %r\n", s); goto wait; }

    s = uefi_call_wrapper(FS->OpenVolume, 2, FS, &Root);
    if (EFI_ERROR(s)) { Print(L"OpenVolume: %r\n", s); goto wait; }

    s = uefi_call_wrapper(Root->Open, 5, Root, &File,
                          L"gpt.bin", EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR(s)) {
        Print(L"Open gpt.bin: %r\n", s);
        Print(L"Put gpt.bin on USB root!\n");
        goto wait;
    }
    Print(L"Opened gpt.bin\n");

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

    Print(L"eMMC: %ld MB, BlockSize=%d\n",
          MultU64x32(Bio->Media->LastBlock + 1, Bio->Media->BlockSize) / 1048576,
          Bio->Media->BlockSize);
    Print(L"\nENTER=write, other=abort\n");

    uefi_call_wrapper(ST->ConIn->Reset, 2, ST->ConIn, FALSE);
    uefi_call_wrapper(BS->WaitForEvent, 3, 1, &ST->ConIn->WaitForKey, &i);
    uefi_call_wrapper(ST->ConIn->ReadKeyStroke, 2, ST->ConIn, &Key);
    if (Key.UnicodeChar != 0x000D) { Print(L"Aborted\n"); goto wait; }

    Print(L"Writing");
    for (Lba = 0; Lba < SECTORS_TO_WRITE; Lba++) {
        Sz = 512;
        s = uefi_call_wrapper(File->Read, 3, File, &Sz, Buf);
        if (EFI_ERROR(s) || Sz == 0) break;
        if (Sz < 512) for (i = Sz; i < 512; i++) Buf[i] = 0;

        s = uefi_call_wrapper(Bio->WriteBlocks, 5, Bio,
                              Bio->Media->MediaId, Lba, 512, Buf);
        if (EFI_ERROR(s)) {
            Print(L"\nWrite LBA %ld FAIL: %r\n", Lba, s);
            goto wait;
        }
        if ((Lba & 0xFF) == 0) Print(L".");
    }

    uefi_call_wrapper(Bio->FlushBlocks, 1, Bio);
    uefi_call_wrapper(File->Close, 1, File);

    Print(L"\nWritten %ld sectors\n", Lba);

    s = uefi_call_wrapper(Bio->ReadBlocks, 5, Bio,
                          Bio->Media->MediaId, 1, 512, Buf);
    if (!EFI_ERROR(s) && Buf[0]=='E' && Buf[1]=='F' && Buf[2]=='I' && Buf[3]==' ')
        Print(L"Verify: EFI PART OK!\n");
    else
        Print(L"Verify: FAIL\n");

wait:
    Print(L"\nPress any key\n");
    uefi_call_wrapper(ST->ConIn->Reset, 2, ST->ConIn, FALSE);
    uefi_call_wrapper(BS->WaitForEvent, 3, 1, &ST->ConIn->WaitForKey, &i);
    uefi_call_wrapper(ST->ConIn->ReadKeyStroke, 2, ST->ConIn, &Key);
    return EFI_SUCCESS;
}
