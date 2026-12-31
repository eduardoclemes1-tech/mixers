# IA_MEMORY — Mixers 🎚️

> Arquivo de memória persistente para sessões de desenvolvimento com IA (sincronizado via GitHub entre máquinas).
> Repositório 100% independente do Zefir (`https://github.com/eduardoclemes1-tech/mixers`).

## 1. Visão Geral do Projeto
- **Nome:** Mixers
- **Repositório:** `https://github.com/eduardoclemes1-tech/mixers`
- **Plataforma:** Windows 10 e Windows 11 (`win-x64`, 100% nativo)
- **Stack:** C# 12 + WPF (`.NET 8`, `net8.0-windows10.0.19041.0`) + `NAudio.Wasapi`, single-file self-contained (`Mixers.exe`) + instalador oficial Inno Setup (`Mixers-Setup.exe`).
- **Identidade visual:** Mesma linguagem visual **Windows 11 Fluent Grafite** do Zefir (`ACCENT_ENABLE_BLURBEHIND = 3` compatível com 144Hz–240Hz, zero `DropShadowEffect`, cor dinâmica sincronizada com o Windows + contraste automático `AccentOnFill`, ícones `Segoe MDL2 Assets`, OSD empilhado grafite e ícone oficial `Mixers.ico` embutido).
- **Versão atual:** `v3.2.1`

## 2. Arquitetura (`MixersWpf/`)
- `App.xaml` / `App.xaml.cs` — Instância única com `EventWaitHandle` (reabre painel no 2º clique), suporte a `--uninstall` / `--quiet` / `--install-handoff`, estilos Fluent Grafite dinâmicos (`AccordionHeaderButtonStyle`, `DarkTextBoxStyle`, `DarkComboBoxStyle`, `DarkComboBoxItemStyle`), log thread-safe com rotação em 512 KB.
- `MainWindow.xaml` + **4 arquivos `partial class MainWindow`**:
  - `MainWindow.xaml.cs` (núcleo, tema dinâmico do SO, flyout, ponte opcional `Zefir ↔ Mixers`, encerramento)
  - `MainWindow.Audio.cs` (sessões WASAPI, sliders de apps, microfones, Modo Call, seletor de saída, mídia SMTC)
  - `MainWindow.AutoAudio.cs` (troca automática Fone ↔ Caixa + mic opcional por jogos ou calls de voz, override manual, chips editáveis de jogos)
  - `MainWindow.Settings.cs` (ajustes em cards, 3 atalhos globais, instalação/desinstalação no Windows, auto-update)
- `Controls/`:
  - `VolumeSliderControl.cs` — Slider DirectX GPU com brushes congelados e medidor de pico ao vivo integrado.
  - `OsdWindow.cs` — Notificações flutuantes empilháveis (até 3 cards) click-through (`WS_EX_NOACTIVATE` pré-aplicado via `EnsureHandle()` + guarda FSE).
- `Services/`:
  - `AudioService.cs`, `AutoAudioSwitchService.cs`, `OpenAppsService.cs`, `MediaInfoService.cs`, `IconService.cs`, `HotkeyService.cs`, `SettingsService.cs`, `TrayService.cs`, `WindowsThemeService.cs`, `UpdateService.cs`, `ZefirBridgeService.cs`, `InstallationService.cs`.
- `installer/MixersSetup.iss` — Instalador oficial per-user em Português (`Mixers-Setup.exe`).
- `Mixers.Tests/` — Suite de testes automatizados xUnit rodando no GitHub Actions antes do build.
- `linux/` — Port nativo para Linux (`C++20` + `Qt 6` + `libpulse`/PipeWire + D-Bus/MPRIS2 + Wayland/X11), com:
  - `src/services/` (espelha os serviços do Windows, incluindo sync de cor via XDG Portal / Noctalia `noctalia.toml` / KDE, multi-porta ALSA, fix Realtek `Auto-Mute Mode`, roteamento por app via `pa_context_move_sink_input_by_name`, detecção Steam/Proton e Discord listening-only).
  - `tests/CoreServicesTests.cpp` — Suite `QtTest` (20 testes) executada em `.github/workflows/build-linux.yml`.

## 3. Regras de Ouro (NUNCA regredir!)
1. **100% independente do Zefir:** a ponte `ZefirBridgeService` é totalmente opcional e consome 0% CPU quando o Zefir não está rodando.
2. **Zero interferência em jogos/anti-cheats:** jamais instalar `WH_MOUSE_LL` permanente (apenas sob hover da bandeja por 1,4 s), priorizar `ParseSessionIdentifier` / `QueryFullProcessImageName`, nunca abrir handle invasivo em jogos.
3. **Fluidez DWM 144Hz–240Hz:** manter `ACCENT_ENABLE_BLURBEHIND (3)` (nunca `4`) e zero `DropShadowEffect`.
4. **Build & Release:** `.github/workflows/build-windows.yml` roda `dotnet test` (xUnit), compila `Mixers.exe` e `Mixers-Setup.exe` (Inno Setup) e publica na Release ao subir tag `v*`.

## 4. Histórico de Versões
- **`v2.1.0` – `v2.2.2`**: Mixer WASAPI multi-saída, todos os apps abertos (UWP/WebView2/Steam), pré-volume síncrono, SMTC Play/Pause dinâmico, ícones UWP e filtro de sessões zumbis.
- **`v2.3.0`** (2026-12-03): Ponte local opcional `Zefir ↔ Mixers`.
- **`v2.3.1`** (2026-12-03): Remoção do `WH_MOUSE_LL` permanente, fix blur DWM 180Hz (`BLURBEHIND`) e liberação da UI thread.
- **`v3.0.0`** (2026-12-16): Novo visual **Windows 11 Fluent Grafite** idêntico ao Zefir (cor dinâmica do SO + contraste automático), OSD empilhado grafite com guarda FSE, 9 bugs reais corrigidos (case-insensitive `SettingsService`, `HICON` leak `TrayService`, `EventWaitHandle` 2ª instância, `ReleaseComObject` `IPolicyConfig`, validação PE + cache-buster `UpdateService`, log com rotação, `CallApps` expandido + ducking em novas sessões Zefir, `--minimized` mic state), modularização em `partial` classes, ícone `Mixers.ico` embutido, instalador oficial **`Mixers-Setup.exe`** (Menu Iniciar + Área de Trabalho + Painel de Controle) e suite **xUnit (`Mixers.Tests`)** no CI.
- **`v3.1.0`** (2026-12-16): **Troca Automática de Áudio** (`AutoAudioSwitchService` + `MainWindow.AutoAudio.cs`) com suporte a troca automática Fone ↔ Caixa + Microfone opcional ao abrir jogos (`WatchedGameProcesses` editável + aliases) ou entrar em call de voz (`Discord`, `DiscordPTB`, `DiscordCanary`, `Vesktop`, `ArmCord`, `TeamSpeak 3/5`), restauração inteligente, respeito a override manual, aviso Bluetooth Hands-Free, unificação com `CycleOutputHotkey` e polimentos (`IconService` cache cap + shutdown-safe `BeginInvoke` + `[PreserveSig]` em `IPolicyConfig`).
- **`v3.2.0`** (2026-12-19): **Fix definitivo da detecção de call no Discord** (substituído COM duplicado que causava `InvalidCastException` por `NAudio.CoreAudioApi.MMDeviceEnumerator` + fallback `GetSessionIdentifier` + `DiscordSystemHelper`), **eventos WASAPI em tempo real de captura (`CaptureActivityChanged`, reação ~160 ms)**, **velocidade configurável (`0,5s`/`1,5s`/`2,5s`)**, **carência real em segundos (`0s`/`1s`/`2s`/`5s`)**, **volume Master separado Fone/Caixa**, **lista editável de apps de Call**, botão de atalho Fone ↔ Caixa no card, restauração ao encerrar e integração do `AutoDuckOnCall`.
- **`v3.2.1`** (2026-12-19): **Manutenção e otimização profunda** — zero vazamento COM em `IsVoiceCallActive`, thread-safety + poda de sessões expiradas em `CaptureEndpointEntry`, dirty flags separados (`Render` vs. `Capture`), polling inteligente (reação ~160 ms + revalidação 1,5s / bandeja 2s), shutdown seguro no `ZefirBridgeService`, cache estático + subtítulo dinâmico no `OsdWindow`, volume por perfil no cabeçalho e deduplicação (`TrySetDefaultEndpointCom`, `TryWithRenderDevice`, `RenderProcessChipsPanel`).
