#include <efi.h>
#include <efilib.h>

/* eMMC boot partition 1 = 4MB = 8192 sectors */
#define BOOT1_SECTORS 8192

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
    static UINT8 VBuf[512];
    UINTN Sz;
    EFI_LBA Lba;
    EFI_INPUT_KEY Key;
    UINTN Errors = 0;

    InitializeLib(ImageHandle, SystemTable);
    Print(L"=== Boot Partition 1 Writer ===\n\n");

    /* Get filesystem where this .efi lives */
    s = uefi_call_wrapper(BS->HandleProtocol, 3, ImageHandle,
                          &LoadedImageProtocol, (void**)&LI);
    if (EFI_ERROR(s)) { Print(L"LoadedImage: %r\n", s); goto wait; }

    s = uefi_call_wrapper(BS->HandleProtocol, 3, LI->DeviceHandle,
                          &FileSystemProtocol, (void**)&FS);
    if (EFI_ERROR(s)) { Print(L"FileSystem: %r\n", s); goto wait; }

    s = uefi_call_wrapper(FS->OpenVolume, 2, FS, &Root);
    if (EFI_ERROR(s)) { Print(L"OpenVolume: %r\n", s); goto wait; }

    /* Open patch file */
    s = uefi_call_wrapper(Root->Open, 5, Root, &File,
                          L"boot1_patch.bin", EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR(s)) {
        Print(L"Cannot open boot1_patch.bin: %r\n", s);
        Print(L"Put boot1_patch.bin on the same drive!\n");
        goto wait;
    }
    Print(L"Opened boot1_patch.bin\n");

    /* Find eMMC boot partition 1
       Boot partitions are exposed as separate BlockIO devices in UEFI.
       They are non-removable, non-logical, and 4MB in size. */
    s = uefi_call_wrapper(BS->LocateHandleBuffer, 5, ByProtocol,
                          &BlockIoProtocol, NULL, &Count, &Handles);
    if (EFI_ERROR(s)) { Print(L"LocateHandleBuffer: %r\n", s); goto wait; }

    Print(L"Found %d BlockIO devices:\n", Count);

    Bio = NULL;
    for (i = 0; i < Count; i++) {
        EFI_BLOCK_IO_PROTOCOL *B;
        s = uefi_call_wrapper(BS->HandleProtocol, 3, Handles[i],
                              &BlockIoProtocol, (void**)&B);
        if (EFI_ERROR(s)) continue;
        if (!B->Media->MediaPresent) continue;

        UINT64 SizeMB = MultU64x32(B->Media->LastBlock + 1, B->Media->BlockSize) / 1048576;
        Print(L"  [%d] %s%s %ldMB blk=%d\n", i,
              B->Media->RemovableMedia ? L"R" : L"F",
              B->Media->LogicalPartition ? L"L" : L"W",
              SizeMB, B->Media->BlockSize);

        /* Boot partition: non-removable, non-logical, exactly 4MB */
        if (!B->Media->RemovableMedia &&
            !B->Media->LogicalPartition &&
            SizeMB == 4) {
            if (Bio == NULL) {
                Bio = B;
                Print(L"    ^^^ Boot partition candidate!\n");
            }
        }
    }
    uefi_call_wrapper(BS->FreePool, 1, Handles);

    if (!Bio) {
        Print(L"\nNo 4MB boot partition found!\n");
        Print(L"Listing all non-removable non-logical devices:\n");
        /* Re-scan and show all candidates */
        s = uefi_call_wrapper(BS->LocateHandleBuffer, 5, ByProtocol,
                              &BlockIoProtocol, NULL, &Count, &Handles);
        for (i = 0; i < Count; i++) {
            EFI_BLOCK_IO_PROTOCOL *B;
            s = uefi_call_wrapper(BS->HandleProtocol, 3, Handles[i],
                                  &BlockIoProtocol, (void**)&B);
            if (EFI_ERROR(s) || !B->Media->MediaPresent) continue;
            if (B->Media->RemovableMedia || B->Media->LogicalPartition) continue;
            UINT64 SizeMB = MultU64x32(B->Media->LastBlock + 1, B->Media->BlockSize) / 1048576;
            Print(L"  Size=%ldMB LastBlock=%ld\n", SizeMB, B->Media->LastBlock);
        }
        uefi_call_wrapper(BS->FreePool, 1, Handles);
        goto wait;
    }

    /* Verify: read LBA 0 and check for _FVH at offset 0x28 */
    s = uefi_call_wrapper(Bio->ReadBlocks, 5, Bio,
                          Bio->Media->MediaId, 0, 512, Buf);
    if (EFI_ERROR(s)) { Print(L"Read LBA0: %r\n", s); goto wait; }

    if (Buf[0x28] == '_' && Buf[0x29] == 'F' && Buf[0x2A] == 'V' && Buf[0x2B] == 'H') {
        Print(L"\n_FVH confirmed at LBA0+0x28 - this is a boot partition!\n");
    } else {
        Print(L"\nWARNING: _FVH not found! This may not be boot partition!\n");
        Print(L"First bytes: %02x %02x %02x %02x\n", Buf[0x28], Buf[0x29], Buf[0x2A], Buf[0x2B]);
        Print(L"Continue anyway? ENTER=yes, other=abort\n");
        uefi_call_wrapper(ST->ConIn->Reset, 2, ST->ConIn, FALSE);
        uefi_call_wrapper(BS->WaitForEvent, 3, 1, &ST->ConIn->WaitForKey, &i);
        uefi_call_wrapper(ST->ConIn->ReadKeyStroke, 2, ST->ConIn, &Key);
        if (Key.UnicodeChar != 0x000D) { Print(L"Aborted\n"); goto wait; }
    }

    Print(L"\nWill write %d sectors (4MB) to boot partition.\n", BOOT1_SECTORS);
    Print(L"ENTER=write, other=abort\n");

    uefi_call_wrapper(ST->ConIn->Reset, 2, ST->ConIn, FALSE);
    uefi_call_wrapper(BS->WaitForEvent, 3, 1, &ST->ConIn->WaitForKey, &i);
    uefi_call_wrapper(ST->ConIn->ReadKeyStroke, 2, ST->ConIn, &Key);
    if (Key.UnicodeChar != 0x000D) { Print(L"Aborted\n"); goto wait; }

    /* Write */
    Print(L"Writing");
    for (Lba = 0; Lba < BOOT1_SECTORS; Lba++) {
        Sz = 512;
        s = uefi_call_wrapper(File->Read, 3, File, &Sz, Buf);
        if (EFI_ERROR(s) || Sz == 0) break;
        if (Sz < 512) for (i = Sz; i < 512; i++) Buf[i] = 0;

        s = uefi_call_wrapper(Bio->WriteBlocks, 5, Bio,
                              Bio->Media->MediaId, Lba, 512, Buf);
        if (EFI_ERROR(s)) {
            Print(L"\nWrite LBA %ld FAIL: %r\n", Lba, s);
            Errors++;
            if (Errors > 3) goto wait;
            continue;
        }
        if ((Lba & 0x3FF) == 0) Print(L".");
    }

    uefi_call_wrapper(Bio->FlushBlocks, 1, Bio);
    Print(L"\nWritten %ld sectors, %ld errors\n", Lba, Errors);

    /* Verify a few sectors */
    Print(L"Verifying...\n");
    uefi_call_wrapper(File->SetPosition, 2, File, 0);
    Errors = 0;
    for (Lba = 0; Lba < BOOT1_SECTORS; Lba++) {
        Sz = 512;
        s = uefi_call_wrapper(File->Read, 3, File, &Sz, Buf);
        if (Sz == 0) break;

        s = uefi_call_wrapper(Bio->ReadBlocks, 5, Bio,
                              Bio->Media->MediaId, Lba, 512, VBuf);
        if (EFI_ERROR(s)) { Errors++; continue; }

        for (i = 0; i < 512; i++) {
            if (Buf[i] != VBuf[i]) { Errors++; break; }
        }
    }

    if (Errors == 0)
        Print(L"VERIFY OK!\n");
    else
        Print(L"VERIFY FAILED: %ld errors\n", Errors);

    uefi_call_wrapper(File->Close, 1, File);

wait:
    Print(L"\nPress any key to exit\n");
    uefi_call_wrapper(ST->ConIn->Reset, 2, ST->ConIn, FALSE);
    uefi_call_wrapper(BS->WaitForEvent, 3, 1, &ST->ConIn->WaitForKey, &i);
    uefi_call_wrapper(ST->ConIn->ReadKeyStroke, 2, ST->ConIn, &Key);
    return EFI_SUCCESS;
}
