#include "stdafx.h"

struct {
	DWORD Length;
	NIC_DRIVER Drivers[0xFF];
} NICs = { 0 };

PDRIVER_DISPATCH DiskControlOriginal = 0, MountControlOriginal = 0, PartControlOriginal = 0, NsiControlOriginal = 0, GpuControlOriginal = 0;

 
#define MAX_DISK_SERIALS 16
#define MAX_DISK_DEVICE_MAP 32
static CHAR DiskSerialIndexed[MAX_DISK_SERIALS][10] = { 0 };
static PDEVICE_OBJECT DiskSerialMapDev[MAX_DISK_DEVICE_MAP] = { 0 };
static CHAR DiskSerialMapVal[MAX_DISK_DEVICE_MAP][10] = { 0 };

static VOID MakeDiskSerial(ULONG index, PCHAR out) {
	static const CHAR alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ1234567890";
	ULONG seed = SEED ^ (0x9E3779B9UL * (index + 1));
	for (ULONG i = 0; i < 9; ++i) {
		out[i] = alphabet[RtlRandomEx(&seed) % (sizeof(alphabet) - 1)];
	}
	out[9] = 0;
}

static PCHAR DiskSerialByIndex(ULONG index) {
	if (index >= MAX_DISK_SERIALS) index = 0;
	if (!DiskSerialIndexed[index][0]) MakeDiskSerial(index, DiskSerialIndexed[index]);
	return DiskSerialIndexed[index];
}



static PCHAR DiskSerialResolve(PDEVICE_OBJECT device, ULONG ordinal) {
	typedef struct { UNICODE_STRING Name; WCHAR Buffer[MAX_PATH + 1]; } NAME_BUF;
	NAME_BUF nb;
	ULONG len = 0;
	ULONG index = ordinal;
	RtlZeroMemory(&nb, sizeof(nb));
	if (device && NT_SUCCESS(ObQueryNameString(device, (POBJECT_NAME_INFORMATION)&nb, sizeof(nb), &len))) {
		ULONG chars = nb.Name.Length / sizeof(WCHAR);
		if (chars > MAX_PATH) chars = MAX_PATH;
		nb.Buffer[chars] = 0;
		PWCHAR p = wcsstr(nb.Buffer, L"Harddisk");
		if (p) {
			ULONG n = 0;
			BOOL any = FALSE;
			p += 8;
			while (*p >= L'0' && *p <= L'9') {
				n = n * 10 + (ULONG)(*p - L'0');
				++p;
				any = TRUE;
				if (n >= MAX_DISK_SERIALS) break;
			}
			if (any && n < MAX_DISK_SERIALS) index = n;
		}
	}
	if (index >= MAX_DISK_SERIALS) index = 0;
	PCHAR s = DiskSerialByIndex(index);
	if (device) {
		ULONG free_slot = MAX_DISK_DEVICE_MAP;
		for (ULONG i = 0; i < MAX_DISK_DEVICE_MAP; ++i) {
			if (DiskSerialMapDev[i] == device) return DiskSerialMapVal[i];
			if (!DiskSerialMapDev[i] && free_slot == MAX_DISK_DEVICE_MAP) free_slot = i;
		}
		if (free_slot < MAX_DISK_DEVICE_MAP) {
			DiskSerialMapDev[free_slot] = device;
			RtlCopyMemory(DiskSerialMapVal[free_slot], s, 10);
			return DiskSerialMapVal[free_slot];
		}
	}
	return s;
}


static PCHAR DiskSerialLookup(PDEVICE_OBJECT device) {
	if (device) {
		for (ULONG i = 0; i < MAX_DISK_DEVICE_MAP; ++i) {
			if (DiskSerialMapDev[i] == device) return DiskSerialMapVal[i];
		}
	}
	return SERIAL;
}

 
NTSTATUS PartInfoIoc(PDEVICE_OBJECT device, PIRP irp, PVOID context) {
	if (context) {
		IOC_REQUEST request = *(PIOC_REQUEST)context;
		ExFreePool(context);

		if (request.BufferLength >= sizeof(PARTITION_INFORMATION_EX)) {
			PPARTITION_INFORMATION_EX info = (PPARTITION_INFORMATION_EX)request.Buffer;
			if (PARTITION_STYLE_GPT == info->PartitionStyle) {
				memset(&info->Gpt.PartitionId, 0, sizeof(GUID));
			}
		}

		if (request.OldRoutine && irp->StackCount > 1) {
			return request.OldRoutine(device, irp, request.OldContext);
		}
	}

	return STATUS_SUCCESS;
}

NTSTATUS PartLayoutIoc(PDEVICE_OBJECT device, PIRP irp, PVOID context) {
	if (context) {
		IOC_REQUEST request = *(PIOC_REQUEST)context;
		ExFreePool(context);

		if (request.BufferLength >= sizeof(DRIVE_LAYOUT_INFORMATION_EX)) {
			PDRIVE_LAYOUT_INFORMATION_EX info = (PDRIVE_LAYOUT_INFORMATION_EX)request.Buffer;
			if (PARTITION_STYLE_GPT == info->PartitionStyle) {
				memset(&info->Gpt.DiskId, 0, sizeof(GUID));
			}
		}

		if (request.OldRoutine && irp->StackCount > 1) {
			return request.OldRoutine(device, irp, request.OldContext);
		}
	}

	return STATUS_SUCCESS;
}

NTSTATUS PartControl(PDEVICE_OBJECT device, PIRP irp) {
	PIO_STACK_LOCATION ioc = IoGetCurrentIrpStackLocation(irp);
	switch (ioc->Parameters.DeviceIoControl.IoControlCode) {
		case IOCTL_DISK_GET_PARTITION_INFO_EX:
			ChangeIoc(ioc, irp, PartInfoIoc);
			break;
		case IOCTL_DISK_GET_DRIVE_LAYOUT_EX:
			ChangeIoc(ioc, irp, PartLayoutIoc);
			break;
	}

	return PartControlOriginal(device, irp);
}

NTSTATUS StorageQueryIoc(PDEVICE_OBJECT device, PIRP irp, PVOID context) {
	if (context) {
		IOC_REQUEST request = *(PIOC_REQUEST)context;
		ExFreePool(context);

		if (request.BufferLength >= sizeof(STORAGE_DEVICE_DESCRIPTOR)) {
			PSTORAGE_DEVICE_DESCRIPTOR desc = (PSTORAGE_DEVICE_DESCRIPTOR)request.Buffer;
			ULONG offset = desc->SerialNumberOffset;
			if (offset && offset < request.BufferLength) {
				strcpy((PCHAR)desc + offset, DiskSerialLookup(device));

				printf("handled StorageQueryIoc\n");
			}
		}

		if (request.OldRoutine && irp->StackCount > 1) {
			return request.OldRoutine(device, irp, request.OldContext);
		}
	}

	return STATUS_SUCCESS;
}

NTSTATUS AtaPassIoc(PDEVICE_OBJECT device, PIRP irp, PVOID context) {
	if (context) {
		IOC_REQUEST request = *(PIOC_REQUEST)context;
		ExFreePool(context);

		if (request.BufferLength >= sizeof(ATA_PASS_THROUGH_EX) + sizeof(PIDENTIFY_DEVICE_DATA)) {
			PATA_PASS_THROUGH_EX pte = (PATA_PASS_THROUGH_EX)request.Buffer;
			ULONG offset = (ULONG)pte->DataBufferOffset;
			if (offset && offset < request.BufferLength) {
				PCHAR serial = (PCHAR)((PIDENTIFY_DEVICE_DATA)((PBYTE)request.Buffer + offset))->SerialNumber;
				SwapEndianess(serial, DiskSerialLookup(device));

				printf("handled AtaPassIoc\n");
			}
		}

		if (request.OldRoutine && irp->StackCount > 1) {
			return request.OldRoutine(device, irp, request.OldContext);
		}
	}

	return STATUS_SUCCESS;
}

NTSTATUS SmartDataIoc(PDEVICE_OBJECT device, PIRP irp, PVOID context) {
	if (context) {
		IOC_REQUEST request = *(PIOC_REQUEST)context;
		ExFreePool(context);

		if (request.BufferLength >= sizeof(SENDCMDOUTPARAMS)) {
			PCHAR serial = ((PIDSECTOR)((PSENDCMDOUTPARAMS)request.Buffer)->bBuffer)->sSerialNumber;
			SwapEndianess(serial, DiskSerialLookup(device));

			printf("handled SmartDataIoc\n");
		}

		if (request.OldRoutine && irp->StackCount > 1) {
			return request.OldRoutine(device, irp, request.OldContext);
		}
	}

	return STATUS_SUCCESS;
}

NTSTATUS DiskControl(PDEVICE_OBJECT device, PIRP irp) {
	PIO_STACK_LOCATION ioc = IoGetCurrentIrpStackLocation(irp);
	switch (ioc->Parameters.DeviceIoControl.IoControlCode) {
		case IOCTL_STORAGE_QUERY_PROPERTY:
			if (StorageDeviceProperty == ((PSTORAGE_PROPERTY_QUERY)irp->AssociatedIrp.SystemBuffer)->PropertyId) {
				ChangeIoc(ioc, irp, StorageQueryIoc);
			}
			break;
		case IOCTL_ATA_PASS_THROUGH:
			ChangeIoc(ioc, irp, AtaPassIoc);
			break;
		case SMART_RCV_DRIVE_DATA:
			ChangeIoc(ioc, irp, SmartDataIoc);
			break;
	}

	return DiskControlOriginal(device, irp);
}

VOID SpoofRaidUnits(RU_REGISTER_INTERFACES RaidUnitRegisterInterfaces, BYTE RaidUnitExtension_SerialNumber_offset) {
	UNICODE_STRING storahci_str = RTL_CONSTANT_STRING(L"\\Driver\\storahci");
	PDRIVER_OBJECT storahci_object = 0;
	
	
	NTSTATUS status = ObReferenceObjectByName(&storahci_str, OBJ_CASE_INSENSITIVE, 0, 0, *IoDriverObjectType, KernelMode, 0, &storahci_object);
	if (NT_SUCCESS(status)) {
		ULONG length = 0;
		if (STATUS_BUFFER_TOO_SMALL == (status = IoEnumerateDeviceObjectList(storahci_object, 0, 0, &length)) && length) {
			ULONG size = length * sizeof(PDEVICE_OBJECT);
			PDEVICE_OBJECT *devices = ExAllocatePool(NonPagedPool, size);
			if (devices) {
				if (NT_SUCCESS(status = IoEnumerateDeviceObjectList(storahci_object, devices, size, &length)) && length) {
					for (ULONG i = 0; i < length; ++i) {
						PDEVICE_OBJECT raidport_object = devices[i];
						
						BYTE buffer[MAX_PATH] = { 0 };
						if (NT_SUCCESS(ObQueryNameString(raidport_object, (POBJECT_NAME_INFORMATION)buffer, sizeof(buffer), &size))) {
							PUNICODE_STRING raidport_str = (PUNICODE_STRING)buffer;

							
							if (wcsstr(raidport_str->Buffer, L"\\RaidPort")) {
								DWORD total = 0, success = 0;
								for (PDEVICE_OBJECT device = raidport_object->DriverObject->DeviceObject; device; device = device->NextDevice) {
									if (FILE_DEVICE_DISK == device->DeviceType) {
										PSTRING serial = (PSTRING)((PBYTE)device->DeviceExtension + RaidUnitExtension_SerialNumber_offset);
										PCHAR disk_serial = DiskSerialResolve(device, total);
										strcpy(serial->Buffer, disk_serial);
										serial->Length = (USHORT)strlen(disk_serial);

										if (NT_SUCCESS(status = RaidUnitRegisterInterfaces(device->DeviceExtension))) {
											++success;
										} else {
											printf("! RaidUnitRegisterInterfaces failed: %p !\n", status);
										}

										++total;
									}
								}

								printf("%wZ: RaidUnitRegisterInterfaces succeeded for %d/%d\n", raidport_str, success, total);
							}
						}

						ObDereferenceObject(raidport_object);
					}
				} else {
					printf("! failed to get storahci devices (got %d): %p !\n", length, status);
				}

				ExFreePool(devices);
			} else {
				printf("! failed to allocated %d storahci devices !\n", length);
			}
		} else {
			printf("! failed to get storahci device list size (got %d): %p !\n", length, status);
		}

		ObDereferenceObject(storahci_object);
	} else {
		printf("! failed to get %wZ: %p !\n", &storahci_object, status);
	}
}

VOID SpoofDisks() {
	SwapControl(RTL_CONSTANT_STRING(L"\\Driver\\partmgr"), PartControl, PartControlOriginal);

	UNICODE_STRING disk_str = RTL_CONSTANT_STRING(L"\\Driver\\Disk");
	PDRIVER_OBJECT disk_object = 0;

	NTSTATUS status = ObReferenceObjectByName(&disk_str, OBJ_CASE_INSENSITIVE, 0, 0, *IoDriverObjectType, KernelMode, 0, &disk_object);
	if (!NT_SUCCESS(status)) {
		printf("! failed to get %wZ: %p !\n", &disk_str, status);
		return;
	}

	AppendSwap(disk_str, &disk_object->MajorFunction[IRP_MJ_DEVICE_CONTROL], DiskControl, DiskControlOriginal);

	DISK_FAIL_PREDICTION DiskEnableDisableFailurePrediction = (DISK_FAIL_PREDICTION)FindPatternImage(disk_object->DriverStart, "\x48\x89\x00\x24\x10\x48\x89\x74\x24\x18\x57\x48\x81\xEC\x90\x00", "xx?xxxxxxxxxxxxx");
	if (DiskEnableDisableFailurePrediction) {
		ULONG length = 0;
		if (STATUS_BUFFER_TOO_SMALL == (status = IoEnumerateDeviceObjectList(disk_object, 0, 0, &length)) && length) {
			ULONG size = length * sizeof(PDEVICE_OBJECT);
			PDEVICE_OBJECT *devices = ExAllocatePool(NonPagedPool, size);
			if (devices) {
				if (NT_SUCCESS(status = IoEnumerateDeviceObjectList(disk_object, devices, size, &length)) && length) {
					ULONG success = 0, total = 0;

					for (ULONG i = 0; i < length; ++i) {
						PDEVICE_OBJECT device = devices[i];

						
						PDEVICE_OBJECT disk = IoGetAttachedDeviceReference(device);
						if (disk) {
							KEVENT event = { 0 };
							KeInitializeEvent(&event, NotificationEvent, FALSE);

							PIRP irp = IoBuildDeviceIoControlRequest(IOCTL_DISK_UPDATE_PROPERTIES, disk, 0, 0, 0, 0, 0, &event, 0);
							if (irp) {
								if (STATUS_PENDING == IoCallDriver(disk, irp)) {
									KeWaitForSingleObject(&event, Executive, KernelMode, FALSE, 0);
								}
							} else {
								printf("! failed to build IoControlRequest !\n");
							}

							ObDereferenceObject(disk);
						}

						PFUNCTIONAL_DEVICE_EXTENSION ext = device->DeviceExtension;
						PCHAR disk_serial = DiskSerialResolve(device, i);
						if (ext) {
							strcpy((PCHAR)ext->DeviceDescriptor + ext->DeviceDescriptor->SerialNumberOffset, disk_serial);

							
							if (NT_SUCCESS(status = DiskEnableDisableFailurePrediction(ext, FALSE))) {
								++success;
							} else {
								printf("! DiskEnableDisableFailurePrediction failed: %p !\n", status);
							}

							++total;
						}
						
						ObDereferenceObject(device);
					}

					printf("disabling smart succeeded for %d/%d\n", success, total);
				} else {
					printf("! failed to get disk devices (got %d): %p !\n", length, status);
				}

				ExFreePool(devices);
			} else {
				printf("! failed to allocated %d disk devices !\n", length);
			}
		} else {
			printf("! failed to get disk device list size (got %d): %p !\n", length, status);
		}
	} else {
		printf("! failed to find DiskEnableDisableFailurePrediction !\n");
	}

	ObDereferenceObject(disk_object);

	
	PVOID storport = GetBaseAddress("storport.sys", 0);
	if (storport) {
		RU_REGISTER_INTERFACES RaidUnitRegisterInterfaces = (RU_REGISTER_INTERFACES)FindPatternImage(storport, "\x48\x8B\xCB\xE8\x00\x00\x00\x00\x48\x8B\xCB\xE8\x00\x00\x00\x00\x85\xC0", "xxxx????xxxx????xx");
		if (RaidUnitRegisterInterfaces) {
			PBYTE RaidUnitExtension_SerialNumber = FindPatternImage(storport, "\x66\x39\x2C\x41", "xxxx");
			if (RaidUnitExtension_SerialNumber) {
				RaidUnitExtension_SerialNumber = FindPattern((PCHAR)RaidUnitExtension_SerialNumber, 32, "\x4C\x8D\x4F", "xxx");
				if (RaidUnitExtension_SerialNumber) {
					BYTE RaidUnitExtension_SerialNumber_offset = *(RaidUnitExtension_SerialNumber + 3);
					RaidUnitRegisterInterfaces = (RU_REGISTER_INTERFACES)((PBYTE)RaidUnitRegisterInterfaces + 8 + *(PINT)((PBYTE)RaidUnitRegisterInterfaces + 4));

					SpoofRaidUnits(RaidUnitRegisterInterfaces, RaidUnitExtension_SerialNumber_offset);
				} else {
					printf("! failed to find RaidUnitExtension_SerialNumber (1) !\n");
				}
			} else {
				printf("! failed to find RaidUnitExtension_SerialNumber (0) !\n");
			}
		} else {
			printf("! failed to find RaidUnitRegisterInterfaces !\n");
		}
	} else {
		printf("! failed to get \"storport.sys\" !\n");
	}
}

 
NTSTATUS MountPointsIoc(PDEVICE_OBJECT device, PIRP irp, PVOID context) {
	if (context) {
		IOC_REQUEST request = *(PIOC_REQUEST)context;
		ExFreePool(context);

		if (request.BufferLength >= sizeof(MOUNTMGR_MOUNT_POINTS)) {
			PMOUNTMGR_MOUNT_POINTS points = (PMOUNTMGR_MOUNT_POINTS)request.Buffer;
			for (DWORD i = 0; i < points->NumberOfMountPoints; ++i) {
				PMOUNTMGR_MOUNT_POINT point = &points->MountPoints[i];
				if (point->UniqueIdOffset) {
					point->UniqueIdLength = 0;
				}

				
				
				
				
			}
		}

		if (request.OldRoutine && irp->StackCount > 1) {
			return request.OldRoutine(device, irp, request.OldContext);
		}
	}

	return STATUS_SUCCESS;
}

NTSTATUS MountUniqueIoc(PDEVICE_OBJECT device, PIRP irp, PVOID context) {
	if (context) {
		IOC_REQUEST request = *(PIOC_REQUEST)context;
		ExFreePool(context);

		if (request.BufferLength >= sizeof(MOUNTDEV_UNIQUE_ID)) {
			((PMOUNTDEV_UNIQUE_ID)request.Buffer)->UniqueIdLength = 0;
		}

		if (request.OldRoutine && irp->StackCount > 1) {
			return request.OldRoutine(device, irp, request.OldContext);
		}
	}

	return STATUS_SUCCESS;
}

NTSTATUS MountControl(PDEVICE_OBJECT device, PIRP irp) {
	PIO_STACK_LOCATION ioc = IoGetCurrentIrpStackLocation(irp);
	switch (ioc->Parameters.DeviceIoControl.IoControlCode) {
		case IOCTL_MOUNTMGR_QUERY_POINTS:
			ChangeIoc(ioc, irp, MountPointsIoc);
			break;
		case IOCTL_MOUNTDEV_QUERY_UNIQUE_ID:
			ChangeIoc(ioc, irp, MountUniqueIoc);
			break;
	}

	return MountControlOriginal(device, irp);
}


void SpoofVolumes() {
	SwapControl(RTL_CONSTANT_STRING(L"\\Driver\\mountmgr"), MountControl, MountControlOriginal);
}

 
static PDRIVER_DISPATCH VolumeControlOriginal = 0;
static ULONG FakeVolumeSerial = 0;

NTSTATUS VolumeControl(PDEVICE_OBJECT device, PIRP irp) {
	PIO_STACK_LOCATION ioc = IoGetCurrentIrpStackLocation(irp);
	BOOLEAN want = FakeVolumeSerial != 0 &&
		ioc->MajorFunction == IRP_MJ_QUERY_VOLUME_INFORMATION &&
		ioc->Parameters.QueryVolume.FsInformationClass == FileFsVolumeInformation;

	
	
	
	
	NTSTATUS status = VolumeControlOriginal(device, irp);
	if (want && status != STATUS_PENDING && NT_SUCCESS(status) && NT_SUCCESS(irp->IoStatus.Status)) {
		PVOID buffer = irp->AssociatedIrp.SystemBuffer;
		if (buffer && irp->IoStatus.Information >= 12) {
			((PFILE_FS_VOLUME_INFORMATION)buffer)->VolumeSerialNumber = FakeVolumeSerial;
		}
	}
	return status;
}

VOID SpoofVolumeSerial() {
	UNICODE_STRING ntfs_str;
	PDRIVER_OBJECT ntfs_object = 0;
	NTSTATUS status;

	FakeVolumeSerial = (ULONG)RtlRandomEx((PULONG)&SEED) | 1UL;
	if (FakeVolumeSerial == 0) FakeVolumeSerial = 0x4D5A1234;

	RtlInitUnicodeString(&ntfs_str, L"\\FileSystem\\Ntfs");
	status = ObReferenceObjectByName(&ntfs_str, OBJ_CASE_INSENSITIVE, 0, 0, *IoDriverObjectType, KernelMode, 0, &ntfs_object);
	if (!NT_SUCCESS(status)) {
		RtlInitUnicodeString(&ntfs_str, L"\\Driver\\ntfs");
		status = ObReferenceObjectByName(&ntfs_str, OBJ_CASE_INSENSITIVE, 0, 0, *IoDriverObjectType, KernelMode, 0, &ntfs_object);
	}
	if (NT_SUCCESS(status)) {
		AppendSwap(ntfs_str, &ntfs_object->MajorFunction[IRP_MJ_QUERY_VOLUME_INFORMATION], VolumeControl, VolumeControlOriginal);
		ObDereferenceObject(ntfs_object);
		printf("volume serial hook active: %08X\n", FakeVolumeSerial);
	} else {
		printf("! failed to get \\FileSystem\\Ntfs: %p !\n", status);
	}
}

 
NTSTATUS NICIoc(PDEVICE_OBJECT device, PIRP irp, PVOID context) {
	if (context) {
		IOC_REQUEST request = *(PIOC_REQUEST)context;
		ExFreePool(context);

		if (irp->MdlAddress) {
			PBYTE mac = (PBYTE)MmGetSystemAddressForMdl(irp->MdlAddress);
			
			SpoofBuffer(SEED, mac + 3, 3);

			printf("handled NICIoc\n");
		}

		if (request.OldRoutine && irp->StackCount > 1) {
			return request.OldRoutine(device, irp, request.OldContext);
		}
	}

	return STATUS_SUCCESS;
}

NTSTATUS NICControl(PDEVICE_OBJECT device, PIRP irp) {
	for (DWORD i = 0; i < NICs.Length; ++i) {
		PNIC_DRIVER driver = &NICs.Drivers[i];

		if (driver->Original && driver->DriverObject == device->DriverObject) {
			PIO_STACK_LOCATION ioc = IoGetCurrentIrpStackLocation(irp);
			switch (ioc->Parameters.DeviceIoControl.IoControlCode) {
				case IOCTL_NDIS_QUERY_GLOBAL_STATS: {
					switch (*(PDWORD)irp->AssociatedIrp.SystemBuffer) {
						case OID_802_3_PERMANENT_ADDRESS:
						case OID_802_3_CURRENT_ADDRESS:
						case OID_802_5_PERMANENT_ADDRESS:
						case OID_802_5_CURRENT_ADDRESS:
							ChangeIoc(ioc, irp, NICIoc);
							break;
					}

					break;
				}
			}

			return driver->Original(device, irp);
		}
	}

	return STATUS_SUCCESS;
}

NTSTATUS NsiControl(PDEVICE_OBJECT device, PIRP irp) {
	PIO_STACK_LOCATION ioc = IoGetCurrentIrpStackLocation(irp);
	switch (ioc->Parameters.DeviceIoControl.IoControlCode) {
		case IOCTL_NSI_PROXY_ARP: {
			DWORD length = ioc->Parameters.DeviceIoControl.OutputBufferLength;
			NTSTATUS ret = NsiControlOriginal(device, irp);

			PNSI_PARAMS params = (PNSI_PARAMS)irp->UserBuffer;
			if (params && NSI_PARAMS_ARP == params->Type) {
				memset(irp->UserBuffer, 0, length);

				printf("handled ARP table\n");
			}

			return ret;
		}
	}

	return NsiControlOriginal(device, irp);
}

VOID SpoofNIC() {
	SwapControl(RTL_CONSTANT_STRING(L"\\Driver\\nsiproxy"), NsiControl, NsiControlOriginal);

	PVOID base = GetBaseAddress("ndis.sys", 0);
	if (!base) {
		printf("! failed to get \"ndis.sys\" !\n");
		return;
	}

	PNDIS_FILTER_BLOCK ndisGlobalFilterList = FindPatternImage(base, "\x40\x8A\xF0\x48\x8B\x05", "xxxxxx");
	if (ndisGlobalFilterList) {
		PDWORD ndisFilter_IfBlock = FindPatternImage(base, "\x48\x85\x00\x0F\x84\x00\x00\x00\x00\x00\x8B\x00\x00\x00\x00\x00\x33", "xx?xx?????x???xxx");
		if (ndisFilter_IfBlock) {
			DWORD ndisFilter_IfBlock_offset = *(PDWORD)((PBYTE)ndisFilter_IfBlock + 12);

			ndisGlobalFilterList = (PNDIS_FILTER_BLOCK)((PBYTE)ndisGlobalFilterList + 3);
			ndisGlobalFilterList = *(PNDIS_FILTER_BLOCK *)((PBYTE)ndisGlobalFilterList + 7 + *(PINT)((PBYTE)ndisGlobalFilterList + 3));

			DWORD count = 0;
			for (PNDIS_FILTER_BLOCK filter = ndisGlobalFilterList; filter; filter = filter->NextFilter) {
				PNDIS_IF_BLOCK block = *(PNDIS_IF_BLOCK *)((PBYTE)filter + ndisFilter_IfBlock_offset);
				if (block) {
					PWCHAR copy = SafeCopy(filter->FilterInstanceName->Buffer, MAX_PATH);
					if (copy) {
						WCHAR adapter[MAX_PATH] = { 0 };
						swprintf(adapter, L"\\Device\\%ws", TrimGUID(copy, MAX_PATH / 2));
						ExFreePool(copy);

						printf("found NIC %ws\n", adapter);

						UNICODE_STRING name = { 0 };
						RtlInitUnicodeString(&name, adapter);

						PFILE_OBJECT file = 0;
						PDEVICE_OBJECT device = 0;

						NTSTATUS status = IoGetDeviceObjectPointer(&name, FILE_READ_DATA, &file, &device);
						if (NT_SUCCESS(status)) {
							PDRIVER_OBJECT driver = device->DriverObject;
							if (driver) {
								BOOL exists = FALSE;
								for (DWORD i = 0; i < NICs.Length; ++i) {
									if (NICs.Drivers[i].DriverObject == driver) {
										exists = TRUE;
										break;
									}
								}

								if (exists) {
									printf("%wZ already swapped\n", &driver->DriverName);
								} else {
									PNIC_DRIVER nic = &NICs.Drivers[NICs.Length];
									nic->DriverObject = driver;

									AppendSwap(driver->DriverName, &driver->MajorFunction[IRP_MJ_DEVICE_CONTROL], NICControl, nic->Original);

									++NICs.Length;
								}
							}

							
							ObDereferenceObject(file);
						} else {
							printf("! failed to get %wZ: %p !\n", &name, status);
						}
					}

					
					PIF_PHYSICAL_ADDRESS_LH addr = &block->ifPhysAddress;
					if (addr->Length == 6) SpoofBuffer(SEED, addr->Address + 3, 3);
					else SpoofBuffer(SEED, addr->Address, addr->Length);
					addr = &block->PermanentPhysAddress;
					if (addr->Length == 6) SpoofBuffer(SEED, addr->Address + 3, 3);
					else SpoofBuffer(SEED, addr->Address, addr->Length);

					++count;
				}
			}

			printf("handled %d MACs\n", count);
		} else {
			printf("! failed to find ndisFilter_IfBlock !\n");
		}
	} else {
		printf("! failed to find ndisGlobalFilterList !\n");
	}
}

 
typedef struct _SMBIOS_HEADER {
	UCHAR Type;
	UCHAR Length;
	USHORT Handle;
} SMBIOS_HEADER, *PSMBIOS_HEADER;

static PCHAR SmbiosGetString(PSMBIOS_HEADER header, UCHAR index, PCHAR end) {
	PCHAR s;
	if (!index) return 0;
	s = (PCHAR)header + header->Length;
	if (s >= end || *s == 0) return 0;
	while (--index) {
		while (s < end && *s) ++s;
		if (s >= end) return 0;
		++s;
		if (s >= end || *s == 0) return 0;
	}
	return (s < end && *s) ? s : 0;
}

static CHAR SmbiosRandChar() {
	static const CHAR alphabet[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
	return alphabet[RtlRandomEx((PULONG)&SEED) % (sizeof(alphabet) - 1)];
}

static VOID SmbiosRandomizeString(PSMBIOS_HEADER header, UCHAR index, BOOL date, PCHAR end) {
	PCHAR s = SmbiosGetString(header, index, end);
	SIZE_T len, i;
	if (!s) return;
	len = strlen(s);
	if (len < 1 || len > 64) return;
	if (date && len == 10 && s[2] == '/' && s[5] == '/') {
		ULONG mo = 1 + RtlRandomEx((PULONG)&SEED) % 12;
		ULONG dy = 1 + RtlRandomEx((PULONG)&SEED) % 28;
		ULONG yr = 2018 + RtlRandomEx((PULONG)&SEED) % 8;
		s[0] = (CHAR)('0' + mo / 10); s[1] = (CHAR)('0' + mo % 10);
		s[3] = (CHAR)('0' + dy / 10); s[4] = (CHAR)('0' + dy % 10);
		s[6] = (CHAR)('0' + yr / 1000); s[7] = (CHAR)('0' + (yr / 100) % 10);
		s[8] = (CHAR)('0' + (yr / 10) % 10); s[9] = (CHAR)('0' + yr % 10);
		return;
	}
	for (i = 0; i < len; ++i) {
		if (s[i] != ' ') s[i] = SmbiosRandChar();
	}
}

static VOID SpoofSmbiosBuffer(PUCHAR buf, ULONG size) {
	ULONG off = 0;
	while (off + sizeof(SMBIOS_HEADER) <= size) {
		PSMBIOS_HEADER h = (PSMBIOS_HEADER)(buf + off);
		ULONG so, next;
		if (h->Length < sizeof(SMBIOS_HEADER) || off + h->Length > size) break;
		if (h->Type == 127) break;
		so = off + h->Length;
		while (so + 1 < size && !(buf[so] == 0 && buf[so + 1] == 0)) ++so;
		if (so + 1 >= size) break;
		next = so + 2;
		{
		PCHAR setEnd = (PCHAR)(buf + next);

		if (h->Type == 0 && h->Length > 0x08) {
			SmbiosRandomizeString(h, buf[off + 0x04], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x05], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x08], TRUE, setEnd);
		} else if (h->Type == 1 && h->Length >= 0x1B) {
			SmbiosRandomizeString(h, buf[off + 0x04], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x05], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x06], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x07], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x19], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x1A], FALSE, setEnd);
			SpoofBuffer(SEED, buf + off + 0x08, 16);
		} else if (h->Type == 2 && h->Length > 0x0A) {
			SmbiosRandomizeString(h, buf[off + 0x04], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x05], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x06], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x07], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x08], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x0A], FALSE, setEnd);
		} else if (h->Type == 3 && h->Length > 0x09) {
			SmbiosRandomizeString(h, buf[off + 0x04], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x06], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x07], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x08], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x09], FALSE, setEnd);
		} else if (h->Type == 4 && h->Length > 0x22) {
			SmbiosRandomizeString(h, buf[off + 0x07], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x10], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x20], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x21], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x22], FALSE, setEnd);
		} else if (h->Type == 17 && h->Length > 0x1A) {
			SmbiosRandomizeString(h, buf[off + 0x17], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x18], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x19], FALSE, setEnd);
			SmbiosRandomizeString(h, buf[off + 0x1A], FALSE, setEnd);
		} else if (h->Type == 11) {
			UCHAR k;
			for (k = 1; k < 16; ++k) {
				PCHAR s = SmbiosGetString(h, k, setEnd);
				PCHAR q;
				if (!s) break;
				for (q = s; *q; ++q) if (*q != ' ') *q = SmbiosRandChar();
			}
		}
		}
		off = next;
	}
}

void SpoofSMBIOS() {
	PVOID base = GetBaseAddress("ntoskrnl.exe", 0);
	PBYTE hit;
	PPHYSICAL_ADDRESS physPtr = 0;
	PULONG lenPtr = 0;
	ULONG len;
	PVOID mapped;

	if (!base) {
		printf("! failed to get \"ntoskrnl.exe\" !\n");
		return;
	}

	PBYTE ExpBootEnvironmentInformation = FindPatternImage(base, "\x0F\x10\x05\x00\x00\x00\x00\x0F\x11\x00\x8B", "xxx????xx?x");
	if (ExpBootEnvironmentInformation) {
		ExpBootEnvironmentInformation = ExpBootEnvironmentInformation + 7 + *(PINT)(ExpBootEnvironmentInformation + 3);
		SpoofBuffer(SEED, ExpBootEnvironmentInformation, 16);

		printf("handled ExpBootEnvironmentInformation\n");
	} else {
		printf("! ExpBootEnvironmentInformation not found !\n");
	}

	hit = FindPatternImage(base, "\x48\x8B\x0D\x00\x00\x00\x00\x48\x85\xC9\x74\x00\x8B\x15", "xxx????xxxx?xx");
	if (hit) {
		physPtr = (PPHYSICAL_ADDRESS)(hit + 7 + *(PINT)(hit + 3));
		
		lenPtr = (PULONG)(hit + 18 + *(PINT)(hit + 14));
		if (*lenPtr < 0x100 || *lenPtr > 0x400000) lenPtr = 0;
	}
	if (!lenPtr) {
		PBYTE sizeScan = FindPatternImage(base, "\x8B\x1D\x00\x00\x00\x00\x48\x8B\xD0\x44\x8B\xC3\x48\x8B\xCD\xE8\x00\x00\x00\x00\x8B\xD3\x48\x8B", "xx????xxxxxxxxxx????xxxx");
		if (sizeScan) {
			PULONG cand = (PULONG)(sizeScan + 6 + *(PINT)(sizeScan + 2));
			if (*cand >= 0x100 && *cand <= 0x400000) lenPtr = cand;
		}
	}
	if (!hit || !physPtr || !lenPtr) {
		printf("! WmipSMBiosTablePhysicalAddress/Length not found !\n");
		return;
	}
	if (physPtr->QuadPart == 0) {
		printf("! WmipSMBiosTablePhysicalAddress is null (already spoofed?) !\n");
		return;
	}

	len = *lenPtr;
	if (len < 0x100 || len > 0x400000) {
		printf("! SMBIOS table length invalid: %u !\n", len);
		return;
	}

	mapped = MmMapIoSpace(*physPtr, len, MmNonCached);
	if (!mapped) {
		printf("! failed to map SMBIOS table (%p, %u) !\n", (PVOID)(ULONG_PTR)physPtr->QuadPart, len);
		return;
	}

	
	
	
	SpoofSmbiosBuffer((PUCHAR)mapped, len);
	MmUnmapIoSpace(mapped, len);
	printf("spoofed SMBIOS table in place (%u bytes)\n", len);
}

 
NTSTATUS GpuControl(PDEVICE_OBJECT device, PIRP irp) {
	PIO_STACK_LOCATION ioc = IoGetCurrentIrpStackLocation(irp);
	switch (ioc->Parameters.DeviceIoControl.IoControlCode) {
		case IOCTL_NVIDIA_SMIL: {
			NTSTATUS ret = GpuControlOriginal(device, irp);

			PCHAR buffer = irp->UserBuffer;
			if (buffer) {
				PCHAR copy = SafeCopy(buffer, IOCTL_NVIDIA_SMIL_MAX);
				if (copy) {
					for (DWORD i = 0; i < IOCTL_NVIDIA_SMIL_MAX - 4; ++i) {
						if (0 == memcmp(copy + i, "GPU-", 4)) {
							buffer[i] = 0;

							printf("handled GPU serial\n");
							break;
						}
					}

					ExFreePool(copy);
				}
			}

			return ret;
		}
	}

	return GpuControlOriginal(device, irp);
}

VOID SpoofGPU() {
	SwapControl(RTL_CONSTANT_STRING(L"\\Driver\\nvlddmkm"), GpuControl, GpuControlOriginal);
}

VOID DriverUnload(PDRIVER_OBJECT driver) {
	UNREFERENCED_PARAMETER(driver);
	printf("-- unloading\n");

	for (DWORD i = 0; i < SWAPS.Length; ++i) {
		PSWAP s = (PSWAP)&SWAPS.Buffer[i];
		if (s->Swap && s->Original) {
			InterlockedExchangePointer(s->Swap, s->Original);
			printf("reverted %wZ swap\n", &s->Name);
		}
	}

	printf("-- unloaded\n");
}

NTSTATUS DriverEntry(PDRIVER_OBJECT driver, PUNICODE_STRING registry_path) {
	UNREFERENCED_PARAMETER(registry_path);
	driver->DriverUnload = DriverUnload;

	ULONG64 time = 0;
	KeQuerySystemTime(&time);
	SEED = (DWORD)time;

	CHAR alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ1234567890";
	for (DWORD i = 0, l = (DWORD)strlen(SERIAL); i < l; ++i) {
		SERIAL[i] = alphabet[RtlRandomEx(&SEED) % (sizeof(alphabet) - 1)];
	}

	printf("++ loading (serial: %s)\n", SERIAL);

	SpoofDisks();
	SpoofVolumes();
	SpoofVolumeSerial();
	SpoofNIC();
	SpoofSMBIOS();
	SpoofGPU();

	printf("++ loaded\n");

	return STATUS_SUCCESS;
}
