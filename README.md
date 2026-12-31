# 🎚️ Mixers — Gerenciador de Volume por Aplicativo para Windows e Linux

<div align="center">

[![Release](https://img.shields.io/github/v/release/eduardoclemes1-tech/mixers?color=0078D4&label=Release)](https://github.com/eduardoclemes1-tech/mixers/releases/latest)
[![Build Windows](https://github.com/eduardoclemes1-tech/mixers/actions/workflows/build-windows.yml/badge.svg)](https://github.com/eduardoclemes1-tech/mixers/actions/workflows/build-windows.yml)
[![Build Linux](https://github.com/eduardoclemes1-tech/mixers/actions/workflows/build-linux.yml/badge.svg)](https://github.com/eduardoclemes1-tech/mixers/actions/workflows/build-linux.yml)
[![Downloads](https://img.shields.io/github/downloads/eduardoclemes1-tech/mixers/total?color=34D399&label=Downloads)](https://github.com/eduardoclemes1-tech/mixers/releases)
[![.NET 8](https://img.shields.io/badge/.NET-8.0-512BD4?logo=dotnet&logoColor=white)](https://dotnet.microsoft.com/download/dotnet/8.0)
[![Qt 6](https://img.shields.io/badge/Linux-C%2B%2B20%20%7C%20Qt%206%20%7C%20PipeWire-41CD52?logo=qt&logoColor=white)](linux/README.md)
[![Windows](https://img.shields.io/badge/Windows-10%20%7C%2011-0078D6?logo=windows&logoColor=white)](https://github.com/eduardoclemes1-tech/mixers/releases/latest)
[![License](https://img.shields.io/badge/license-MIT-green.svg)](LICENSE)

**Um mixer de volume por aplicativo 100% nativo para Windows 10/11 (C# + WPF .NET 8 + WASAPI) e Linux (C++20 + Qt 6 + PipeWire/PulseAudio), com troca automática de áudio para jogos e calls, visual Fluent Grafite sincronizado com o sistema e atualização pelo GitHub Releases.**

</div>

---

## ⬇️ Download para Windows

Escolha a opção que preferir (os links sempre apontam para a versão mais recente):

- 🚀 **[Baixar Mixers-Setup.exe (Recomendado — Instalador oficial Windows)](https://github.com/eduardoclemes1-tech/mixers/releases/latest/download/Mixers-Setup.exe)** — instala sem pedir Admin, cria atalho no **Menu Iniciar** e **Área de Trabalho** e aparece no **Painel de Controle / Aplicativos Instalados** para desinstalação limpa.
- ⚡ **[Baixar Mixers.exe (Portátil — 1 clique, sem instalar)](https://github.com/eduardoclemes1-tech/mixers/releases/latest/download/Mixers.exe)**
- 📦 **[Baixar Mixers-Windows.zip](https://github.com/eduardoclemes1-tech/mixers/releases/latest/download/Mixers-Windows.zip)**
- 📋 **[Ver todas as versões e notas (Releases)](https://github.com/eduardoclemes1-tech/mixers/releases)**

---

## 🐧 Versão Nativa para Linux (`linux/`)

Port nativo em **C++20 + Qt 6 + `libpulse` (PipeWire/PulseAudio) + D-Bus/MPRIS2** com paridade visual e funcional com a versão Windows:

- **PipeWire & PulseAudio nativos:** sliders com medidor de pico ao vivo, controle de microfones, botão **`Testar`** e **roteamento de saída por aplicativo** direto no menu de contexto (botão direito no app → **Saída de áudio**).
- **Portas multi-endpoint ALSA & fix Realtek:** alterna entre fone frontal (`analog-output-headphones`) e alto-falantes traseiros (`analog-output-lineout`) na mesma placa, desativando automaticamente o `Auto-Mute Mode` do hardware para manter os alto-falantes ativos mesmo com o fone plugado.
- **Troca Automática Inteligente:** detecta chamadas de voz (Discord / Vesktop / TeamSpeak — inclusive modo apenas ouvindo via `WEBRTC VoiceEngine`) e jogos nativos Linux ou Steam/Proton, alternando Fone ↔ Caixa e voltando ao encerrar.
- **Integração Wayland & X11:** bandeja `StatusNotifierItem` (`org.kde.StatusNotifierWatcher`), notificações nativas `org.freedesktop.Notifications`, controles de mídia **MPRIS2** e sincronização ao vivo da cor de destaque via **XDG Desktop Portal**, **Noctalia/Umbriel** (`~/.config/umbriel/noctalia.toml`) ou **KDE**.

### Compilar e instalar no Linux

```bash
# Ubuntu / Debian
sudo apt install g++ make pkg-config qt6-base-dev libpulse-dev libx11-dev

# Arch / CachyOS
sudo pacman -S gcc make pkgconf qt6-base libpulse libx11

# Compilar, testar e instalar em ~/.local/bin/mixers
make -C linux -j$(nproc)
make -C linux test
make -C linux install
```

Mais detalhes em [`linux/README.md`](linux/README.md).

---

## ✨ Principais Recursos

- 🪟 **Visual nativo Windows 11 (Acrylic + GPU 60/144Hz):** vidro fosco real que desfoca o fundo atrás do painel, cantos retos/quadrados, opção de fundo opaco e **paleta sincronizada automaticamente com a cor de destaque do Windows ao vivo**.
- 🔄 **Todos os apps abertos em tempo real:** detecta instantaneamente aplicativos abertos (janelas da área de trabalho, apps da Microsoft Store/UWP e apps minimizados na bandeja como **Discord**, **WhatsApp**, **Spotify** e **Steam**), vincula áudio de processos WebView2/helpers ao aplicativo real e aplica **pré-volume e pré-mute síncronos** no 1º milissegundo ao tocar áudio.
- 🎧 **Trocar dispositivo de saída com 1 clique & Troca Automática de Áudio:** alterne entre fone, caixa de som e monitor/TV pelo cabeçalho ou atalho global (incluindo microfone opcional), ou ative a **Troca Automática** para mudar para o **Fone** ao abrir jogos ou entrar em calls no **Discord / Vesktop / TeamSpeak** e voltar para a **Caixa / Padrão** ao encerrar — com restauração inteligente e suporte Plug & Play.
- 🎚️ **Sliders estilo EarTrumpet:** trilha fina de `2px` renderizada em DirectX com **medidor de pico branco ao vivo integrado**, pílula vertical slim, ajuste pela roda do mouse e menu de contexto (fixar no topo, restaurar 100% e ocultar).
- 🎨 **Ícones reais dos aplicativos:** extração em múltiplas camadas a partir de `IconPath` WASAPI, `AppxManifest.xml` (Store/UWP), `SHGetFileInfo` e `ExtractAssociatedIcon`.
- 🎙️ **Microfones, Medidor de Voz e Mute Global:** controle de ganho, mute individual, botão **`Testar`**, indicador de nível ao vivo (`Silêncio`, `Baixo`, `Ideal`, `Alto!`) e atalho global exclusivo para mutar todos os microfones.
- 🎵 **Mini controle de mídia (SMTC) & Modo Call:** exibe artista/música atual com botões `⏮ ⏯ ⏭`, abaixa música/navegadores automaticamente durante chamadas, lembra volume e mute por aplicativo e exibe OSD flutuante discreto.
- 🚀 **Bandeja inteligente & Auto-Update:** controle do volume Master rodando o scroll sobre o ícone da bandeja, ícone dinâmico para mudo de som/mic, inicialização com o Windows e atualização em 1 clique direto pelo GitHub Releases.

---

## 🏗️ Arquitetura e Tecnologias

```mermaid
flowchart LR
    UI["WPF + DirectX UI\n(MainWindow, VolumeSliderControl, OsdWindow)"]
    Audio["AudioService\n(NAudio WASAPI + Multi-Endpoint + IPolicyConfig)"]
    OpenApps["OpenAppsService\n(Win32 EnumWindows + Toolhelp32 + WinEventHook)"]
    System["Services do Windows\n(Theme/Acrylic, Icons/UWP, SMTC, Hotkeys, Tray, Updater)"]

    UI <--> Audio
    UI <--> OpenApps
    Audio <--> OpenApps
    UI <--> System
```

- **Linguagem & Runtime:** C# 12 / .NET 8 (`net8.0-windows10.0.19041.0`)
- **Interface:** WPF + DirectX + DWM Acrylic Blur + WinForms NotifyIcon
- **Áudio:** [NAudio.Wasapi](https://github.com/naudio/NAudio) (`IMMNotificationClient`, `IAudioSessionNotification`, `ISimpleAudioVolume`, `IPolicyConfig`)
- **CI/CD:** GitHub Actions compila `Mixers.exe` (single-file self-contained `win-x64`) e publica automaticamente em GitHub Releases a cada tag `v*`.

---

## 📁 Estrutura do Projeto

```text
mixers/
├── .github/
│   ├── ISSUE_TEMPLATE/          # Templates de Bug Report e Feature Request
│   ├── workflows/
│   │   └── build-windows.yml    # Build e publicação automática no GitHub Releases
│   └── PULL_REQUEST_TEMPLATE.md
├── MixersWpf/
│   ├── Controls/
│   │   ├── OsdWindow.cs         # OSD flutuante de volume, mic e troca de saída
│   │   └── VolumeSliderControl.cs
│   ├── Services/
│   │   ├── AudioService.cs           # WASAPI multi-saída, pré-volume síncrono e micros
│   │   ├── AutoAudioSwitchService.cs # Troca automática Fone ↔ Caixa + detecção de calls/jogos
│   │   ├── HotkeyService.cs          # Atalhos globais (combinação ou tecla única)
│   │   ├── IconService.cs            # Extração de ícones Win32 + UWP AppxManifest
│   │   ├── InstallationService.cs    # Instalação/desinstalação no Menu Iniciar e Painel de Controle
│   │   ├── MediaInfoService.cs       # Título da música atual (Windows SMTC)
│   │   ├── OpenAppsService.cs        # Descoberta de apps abertos e vínculo de processo-pai
│   │   ├── SettingsService.cs        # Persistência em %APPDATA%\Mixers\settings.json
│   │   ├── TrayService.cs            # Ícone dinâmico na bandeja + scroll do mouse
│   │   ├── UpdateService.cs          # Auto-update via GitHub Releases API
│   │   ├── WindowsThemeService.cs    # Paleta Fluent Grafite sincronizada com o Windows
│   │   └── ZefirBridgeService.cs     # Ponte local opcional Zefir ↔ Mixers
│   ├── App.xaml / App.xaml.cs
│   ├── MainWindow.xaml / .xaml.cs / .Audio.cs / .AutoAudio.cs / .Settings.cs
│   └── Mixers.csproj
├── Mixers.sln
├── build_windows.bat
├── CHANGELOG.md
├── CONTRIBUTING.md
├── LICENSE
└── README.md
```

---

## 🛠️ Como Compilar e Executar Localmente

### Pré-requisitos
- Windows 10 (build 19041+) ou Windows 11
- [.NET 8 SDK](https://dotnet.microsoft.com/download/dotnet/8.0)

### Comandos

```powershell
# Clonar o repositório
git clone https://github.com/eduardoclemes1-tech/mixers.git
cd mixers

# Compilar a solução
dotnet build

# Executar em modo desenvolvimento
dotnet run --project MixersWpf/Mixers.csproj
```

Para gerar o executável único portátil em `dist\Mixers.exe`:

```powershell
.\build_windows.bat
```

---

## 💡 Dicas de Uso

- **Atalho padrão:** `Ctrl+Alt+M` abre/oculta o painel (você pode personalizar para qualquer tecla ou combinação em **Ajustes**).
- **Botão direito no ícone de um app:** permite **Fixar no topo**, **Restaurar 100%** ou **Ocultar aplicativo**.
- **Roda do mouse na bandeja:** passe o cursor sobre o ícone do Mixers perto do relógio e gire o scroll para controlar o volume geral.

---

## 🤝 Contribuição

Contribuições são bem-vindas! Veja o guia em [`CONTRIBUTING.md`](CONTRIBUTING.md) e o histórico de versões em [`CHANGELOG.md`](CHANGELOG.md).

## 📄 Licença

Distribuído sob a licença **MIT**. Veja o arquivo [`LICENSE`](LICENSE) para mais detalhes.
