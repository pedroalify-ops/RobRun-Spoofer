# HWID Spoofers — Builds (x64, Windows 10)

Compilados em 29/12/2026 nesta máquina:

- **Windows 10 Pro 22H2 x64 (build 19045.6332)**
- **MSVC 14.44.35207** (VS 2022 Build Tools, `cl.exe`/`link.exe` 14.44.35230)
- **Windows SDK 10.0.19041.0** (instalado em `C:\Program Files (x86)\Windows Kits\10`)
- **WDK 10.1.19041.685** (headers/libs `km`, WDF, `stampinf`/`Inf2Cat`, VSIX) — extraído localmente em
  `toolchain\wdk_19041\` a partir dos payloads oficiais do `wdksetup.exe` (SHA-1 conferido contra o
  manifesto do bundle).

> **Por que 19041 e não 28000:** o WDK/SDK 28000 é o kit do Windows 11 / VS 2026. O par correto para
> Windows 10 + VS 2022 é **SDK 10.0.19041 ↔ WDK 10.1.19041**. O `wdksetup.exe` oficial não foi
> instalado no sistema porque (1) o bootstrapper falhou ao baixar os payloads via WinInet
> (`0x80004005`) e (2) o pacote de integração do WDK 19041 só traz VSIX para **VS 2019 (v160)**,
> não para o VS 2022 Build Tools (v170). Por isso os MSIs foram extraídos com `msiexec /a` e a
> compilação é feita direto com `cl.exe`/`link.exe` — não é necessário o toolset MSBuild
> `WindowsKernelModeDriver10.0` registrado.

## Estrutura

```
hwid_builds/
  bin/                          binarios prontos
    btbd_hwid/                  Kernel.sys + User.exe
    mutante/                    mutante.sys
    easy_hwid_spoofer/          hwid_spoofer_kernel.sys + hwid_spoofer_gui.exe
  src/                          repositorios (sem .git)
    btbd_hwid/                  btbd/hwid
    mutante/                    SamuelTulach/mutante
    easy_hwid_spoofer/          FiYHer/EASY-HWID-SPOOFER
  toolchain/wdk_19041/          WDK 10.1.19041.685 extraido (headers km, libs km, WDF, bin, VSIX)
  scripts/build_all.py          script unico que compila tudo
```

## Binários gerados

| Projeto | Arquivo | Tamanho | Tipo | Observação |
|---|---|---|---|---|
| btbd/hwid | `Kernel.sys` | 15.360 B | Driver WDM x64 (Native) | Importa só `ntoskrnl.exe`; `DriverEntry` próprio; sem WDF |
| btbd/hwid | `User.exe` | 159.232 B | Console x64 | CRT estático (`/MT`); mexe em registro/arquivos (dispensa admin para compilar; em execução pede privilégios) |
| mutante | `mutante.sys` | 9.216 B | Driver WDM x64 (Native) | SMBIOS + serial de discos + desativa SMART |
| EASY-HWID-SPOOFER | `hwid_spoofer_kernel.sys` | 22.016 B | Driver WDM x64 (Native) | Cria `\Device\HwidSpoofer` / `\DosDevices\HwidSpoofer`, IOCTLs de disco/SMBIOS/GPU/MAC |
| EASY-HWID-SPOOFER | `hwid_spoofer_gui.exe` | 351.744 B | GUI Win32 x64 | Pede o `.sys` num diálogo, cria serviço `NSpoofer`, inicia e abre `\\.\HwidSpoofer` |

Os `.vcxproj` originais declaram `DriverType=KMDF` + `DriverTargetPlatform=Universal`, mas **o código
é WDM puro** (define `DriverEntry` diretamente e não chama nenhuma API WDF). Por isso os drivers
foram compilados como WDM:

```
cl /c /W3 /O2 /Oi /Gy /GS- /kernel /Zc:inline /fp:precise /Gm- /Zl /GR-
   /D_AMD64_ /DAMD64 /D_WIN64 /DWIN64 /DWINVER=0x0A00 /D_WIN32_WINNT=0x0A00
   /DNTDDI_VERSION=0x0A000008 /DPOOL_NX_OPTIN=1 /D_CRT_SECURE_NO_WARNINGS
   /I <wdk km> /I <wdk km\crt> /I <wdk shared/um> /I <sdk shared/um> /I <msvc include>
link /DRIVER /SUBSYSTEM:NATIVE /ENTRY:DriverEntry /NODEFAULTLIB /NXCOMPAT
   /DYNAMICBASE /OPT:REF /OPT:ICF /MERGE:.rdata=.data /ALIGN:4096
   ntoskrnl.lib hal.lib BufferOverflowK.lib libcntpr.lib ntstrsafe.lib
```

Usuário: `cl /c /W3 /O2 /Oi /Gy /GS /MT ...` (e `/EHsc /std:c++20` na GUI do EASY) + `rc.exe` para o
`.rc`; link `/SUBSYSTEM:CONSOLE` (User.exe) ou `/SUBSYSTEM:WINDOWS` (GUI).

## Recompilar

```
python "C:\Users\Calebe\Documents\Default Project\hwid_builds\scripts\build_all.py"
python "...\build_all.py" btbd       # só btbd/hwid
python "...\build_all.py" mutante    # só mutante
python "...\build_all.py" easy       # só EASY-HWID-SPOOFER
```

Pré-requisitos: VS 2022 Build Tools com MSVC (cl/link) e Windows SDK 10.0.19041.0 instalado. O WDK
já está dentro de `toolchain\wdk_19041` (não depende de `C:\Program Files (x86)\Windows Kits\10\Include\...\km`).

## Como carregar (e o problema da assinatura)

Os `.sys` gerados estão **sem assinatura**. Em Windows 10 x64 com Driver Signature Enforcement ativo
(o normal), `sc create` + `sc start`/`StartService` retorna erro **577** (`ERROR_INVALID_IMAGE_HASH`).
Opções:

1. **Test signing**: como admin, `bcdedit /set testsigning on` + reiniciar (com Secure Boot ligado é
   preciso desligá-lo antes) e assinar o `.sys` com certificado de teste (`makecert`/`signtool`), ou
2. **Mapeador manual** (ex.: kdmapper) — carrega o `.sys` em memória sem assinatura; ou
3. Desligar DSE temporariamente (não recomendado para uso diário).

Detalhes de cada um:

- **btbd/hwid**: `Kernel.sys` não cria device; ele hooka dispatch de disk/mount/part/NIC/GPU e SMBIOS
  ao entrar em `DriverEntry` (tem `DriverUnload` que reverte os swaps). `User.exe` é independente do
  driver: limpa/spoofa chaves de registro e arquivos de rastreamento no user-mode.
- **mutante**: `DriverEntry` altera serial de discos, desativa SMART e ajusta SMBIOS; não registra
  `DriverUnload` (não para via `sc stop` — remoção só após reboot).
- **EASY-HWID-SPOOFER**: abra `hwid_spoofer_gui.exe`, selecione `hwid_spoofer_kernel.sys` e deixe o
  próprio GUI instalar/iniciar o serviço (`NSpoofer`). Ele requer o driver assinado/mapeado para o
  `StartService` funcionar.

## Outros repositórios clonados (não compilados)

| Repo | Status | Motivo |
|---|---|---|
| `semihcevik/hwidspoofer` | não compilado | GUI ImGui/DX9 usa `d3dx9tex.h` + `D3dx9.lib` do **DirectX SDK (June 2010)**, que não está instalado (não vem no Windows SDK). O driver dele é o do btbd/hwid, já compilado aqui. |
| `SamuelTulach/negativespoofer` | não compilado | É um app **UEFI** (SMBIOS antes do boot) com CMake fixando `/usr/bin/g++` + GNU-EFI (`/usr/include/efi`); precisa de WSL/Linux com `gnu-efi`. |
| `sr2echa/Monotone-HWID-Spoofer` | nada a compilar | Só scripts `.bat`/`.ps1` + executáveis prontos (`Volumeid64.exe`, `Monotone.exe`, etc.). |

## Limitações conhecidas (do próprio btbd/hwid)

- IP, SIDs e arquivos específicos de anti-cheat/jogo ainda podem identificar a máquina.
- IOCTLs específicos de NVMe não são tratados.
- Com VPN, carregue o driver depois que o driver TAP da VPN subir.

> Uso por sua conta e risco. Código de terceiros — respeite as licenças dos repositórios originais.
