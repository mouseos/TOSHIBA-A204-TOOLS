#include <efi.h>
#include <efilib.h>

static EFI_GUID SetupGuid = { 0xEC87D643, 0xEBA4, 0x4BB5, {0xA1, 0xE5, 0x3F, 0x3E, 0x36, 0xB2, 0x0D, 0xA9} };

EFI_STATUS EFIAPI efi_main(EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *SystemTable)
{
    EFI_STATUS s;
    UINTN Size;
    UINT8 SetupData[1400];
    EFI_INPUT_KEY Key;
    UINTN i;
    UINT32 Attr;

    InitializeLib(ImageHandle, SystemTable);
    Print(L"=== OS/BOM Selection Changer ===\n\n");

    Size = sizeof(SetupData);
    Attr = 0;
    s = uefi_call_wrapper(RT->GetVariable, 5,
        L"Setup", &SetupGuid, &Attr, &Size, SetupData);

    if (EFI_ERROR(s)) {
        Print(L"Cannot read Setup: %r\n", s);
        goto wait;
    }

    Print(L"Setup: %d bytes, Attr=0x%x\n", Size, Attr);
    Print(L"  BOM Switch (0xF2):     0x%02x (keep as-is)\n", SetupData[0xF2]);
    Print(L"  OS/BOM Selection (0xF1): 0x%02x\n", SetupData[0xF1]);
    Print(L"  BOM Select Valid (0xF0): 0x%02x\n", SetupData[0xF0]);
    Print(L"  Pre-OS/BOM (0xF9):     0x%02x\n", SetupData[0xF9]);
    Print(L"  eMMC WP (0xEE):        0x%02x\n", SetupData[0xEE]);

    /* Show what Windows BOM NVAR had:
       BOM=0x03, OS/BOM=0x00, Valid=0x01, Pre-OS=0x00 */
    Print(L"\nWill change to Windows values:\n");
    Print(L"  OS/BOM Selection: 0x%02x -> 0x00\n", SetupData[0xF1]);
    Print(L"  Pre-OS/BOM:       0x%02x -> 0x00\n", SetupData[0xF9]);
    Print(L"  BOM Switch:       0x%02x (UNCHANGED - match HW GPIO)\n", SetupData[0xF2]);
    Print(L"\nENTER=apply, other=abort\n");

    uefi_call_wrapper(ST->ConIn->Reset, 2, ST->ConIn, FALSE);
    uefi_call_wrapper(BS->WaitForEvent, 3, 1, &ST->ConIn->WaitForKey, &i);
    uefi_call_wrapper(ST->ConIn->ReadKeyStroke, 2, ST->ConIn, &Key);
    if (Key.UnicodeChar != 0x000D) { Print(L"Aborted\n"); goto wait; }

    /* Change OS-related fields to Windows values but keep BOM matching HW */
    SetupData[0xF1] = 0x00;  /* OS/BOM Selection = Windows */
    SetupData[0xF9] = 0x00;  /* Pre-OS/BOM = Windows */
    SetupData[0xF0] = 0x01;  /* BOM Select Valid */
    /* BOM Switch (0xF2) stays at 0x06 to match HW GPIO */
    SetupData[0xEE] = 0x00;  /* eMMC WP = disabled */

    s = uefi_call_wrapper(RT->SetVariable, 5,
        L"Setup", &SetupGuid, Attr, Size, SetupData);

    if (EFI_ERROR(s)) {
        Print(L"SetVariable FAILED: %r\n", s);
    } else {
        Print(L"\nApplied! Verifying...\n");
        Size = sizeof(SetupData);
        s = uefi_call_wrapper(RT->GetVariable, 5,
            L"Setup", &SetupGuid, NULL, &Size, SetupData);
        if (!EFI_ERROR(s)) {
            Print(L"  OS/BOM=0x%02x Pre-OS=0x%02x BOM=0x%02x WP=0x%02x\n",
                SetupData[0xF1], SetupData[0xF9], SetupData[0xF2], SetupData[0xEE]);
        }
        Print(L"\nReboot to test.\n");
    }

wait:
    Print(L"\nPress any key\n");
    uefi_call_wrapper(ST->ConIn->Reset, 2, ST->ConIn, FALSE);
    uefi_call_wrapper(BS->WaitForEvent, 3, 1, &ST->ConIn->WaitForKey, &i);
    uefi_call_wrapper(ST->ConIn->ReadKeyStroke, 2, ST->ConIn, &Key);
    return EFI_SUCCESS;
}
