# Changelog

Todas as mudanças relevantes deste projeto são documentadas neste arquivo.
O formato segue o padrão [Keep a Changelog](https://keepachangelog.com/pt-BR/1.1.0/) e o versionamento segue [Semantic Versioning](https://semver.org/lang/pt-BR/).

## [Unreleased]

### Adicionado
- **Versão nativa para Linux (`linux/`):** port completo em **C++20 + Qt 6 + `libpulse` (PipeWire/PulseAudio) + D-Bus/MPRIS2 + Wayland/X11**, mantendo paridade funcional com o Mixers Windows.
- **CI Linux (`.github/workflows/build-linux.yml`):** compilação automática, execução da suíte de testes unitários (`QtTest` — 20 testes) e empacotamento `Mixers-Linux-x86_64.tar.gz` em `ubuntu-latest`.
- **Roteamento de saída por aplicativo (Linux):** submenu **Saída de áudio** no menu de contexto do app para mover streams individuais entre dispositivos via `pa_context_move_sink_input_by_name`.
- **Sincronização de cor com Noctalia / Umbriel (Linux):** `ThemeService` lê e observa `~/.config/umbriel/noctalia.toml` (`accent_primary`) ao vivo além de XDG Desktop Portal e KDE.
- **Suporte multi-porta ALSA & fix Realtek Auto-Mute (Linux):** alternância direta `analog-output-headphones` ↔ `analog-output-lineout`, detecção de calls (captura e `WEBRTC VoiceEngine` listening-only) e jogos Steam/Proton.
- **Detecção portável do `moc` no `Makefile`:** funciona automaticamente em Arch/CachyOS, Ubuntu/Debian e Fedora.
- **Responsividade e polimento da UI Linux:** janela redimensionável sem cortes (tanto no Mixer quanto nos Ajustes), correção do botão de saída ativa no cabeçalho com ícone dinâmico e texto completo (`Alto-falante`, `Fones de ouvido`, `Microfone frontal`), `QComboBox` com proteção contra estouro horizontal, acordeão de Troca Automática sem corte vertical e nomes/indicador de qualidade visíveis diretamente em cada linha de app e microfone.
- **Resolução consolidada de ícones (Linux):** indexação de arquivos `.desktop` por `Exec`, `StartupWMClass`, `Name` e nome do arquivo, limpeza do sufixo ` (deleted)` em binários atualizados e fallback direto em disco (`hicolor`, Flatpak, `pixmaps` e `Adwaita`).
- **Auto-hide ao clicar fora (Wayland/X11):** reforço com `QGuiApplication::applicationStateChanged` (`Qt::ApplicationInactive`) além de `WindowDeactivate` quando o painel não está fixado.
- **Descoberta de apps Flatpak / Python & ícones PNG (Linux):** `OpenAppsService` extrai `--command=` de `.desktop` Flatpak e resolve binários de interpretadores (ex.: `python3.13 /app/bin/zapzap`), `AudioService` trata `QtWebEngineProcess`, e `IconService` detecta se `qt6-svg` está ausente para priorizar e indexar ícones PNG em `appstream` e `app-info/icons/flatpak`.
- **Sincronização automática de atalhos globais no Umbriel (Wayland):** `HotkeyService` valida (`umbriel config validate`), atualiza atomicamente o `~/.config/umbriel/config.toml` e recarrega (`umbriel config-replace`) ao salvar ou limpar qualquer atalho (`Abrir/ocultar`, `Mute mic`, `Alternar saída`), fazendo teclas personalizadas como `F12` funcionarem imediatamente.

## [3.2.1] - 2026-12-19

### Corrigido
- **Zero vazamento COM em `IsVoiceCallActive` (`AutoAudioSwitchService`):** removidos retornos antecipados no meio da enumeração de microfones/sessões para garantir `Dispose()` em 100% dos dispositivos e sessões.
- **Thread-safety e poda em `CaptureEndpointEntry` (`AudioService`):** sincronização via `lock` entre `OnSessionCreated` e `Dispose()`, flag `_disposed` e remoção automática de sessões expiradas (`AudioSessionStateExpired`).
- **Volume separado (Fone/Caixa) consistente:** `ApplyProfileAndVolume` agora verifica se realmente está trocando de saída antes de sobrescrever o volume salvo, e a troca manual pelo cabeçalho (`DeviceSwitchBtn_Click`) também salva/restaura o volume Master do perfil.
- **Shutdown seguro do `ZefirBridgeService`:** aguarda término da task de fundo com `try/catch` de `ObjectDisposedException` antes de descartar `EventWaitHandle` e `CancellationTokenSource`.
- **`ExtractProcessNameFromSessionId`:** usa `%b` (alinhado com `AudioService.ParseSessionIdentifier`) em vez de `%` simples.

### Otimizado & Limpo
- **Dirty flags separados (`Render` vs. `Capture`)** em `AudioService`: alternar apenas a saída (Fone ↔ Caixa) não derruba nem reconstrói listeners de microfone.
- **Polling inteligente em segundo plano:** `CaptureActivityChanged` mantém reação imediata (~160 ms), enquanto ciclos ociosos revalidam `IsVoiceCallActive` a cada `1,5s` e o sync passivo do ícone da bandeja roda a cada `2s` (redução expressiva de chamadas COM).
- **OSD (`OsdWindow`):** brushes e fontes cacheados estaticamente e atualização correta de subtítulo ao reutilizar `groupKey`.
- **Duplicações eliminadas:** `TrySetDefaultEndpointCom`, `TryWithRenderDevice` e `RenderProcessChipsPanel`.

## [3.2.0] - 2026-12-19

### Corrigido
- **Detecção de call no Discord corrigida (`AutoAudioSwitchService.IsVoiceCallActive`):** eliminada a `System.InvalidCastException` causada pela declaração COM duplicada de `MMDeviceEnumeratorCom` (`BCDE0395-...`) em conflito com o `NAudio.Wasapi`. Agora a leitura de sessões de captura (`DataFlow.Capture`) usa exclusivamente `NAudio.CoreAudioApi.MMDeviceEnumerator`, com fallback por `GetSessionIdentifier` e suporte a `DiscordSystemHelper` (modo experimental de áudio do Discord).
- **Restauração ao encerrar o app (`MainWindow.xaml.cs`):** devolve automaticamente para a caixa de som (e volume Master Desktop, se ativado) ao fechar o Mixers durante um jogo ou call.

### Adicionado
- **Transição quase instantânea (Eventos WASAPI de captura + polling de `500 ms`):** `AudioService` agora monitora `OnSessionCreated`, `OnStateChanged` e `OnSessionDisconnected` em todos os dispositivos de microfone (`CaptureActivityChanged`), reagindo em ~160 ms ao entrar/sair de call no Discord.
- **Velocidade de resposta configurável (`AutoAudioResponseMode`):** alterne entre **Rápido (`0,5s` + eventos)**, **Normal (`1,5s`)** e **Leve (`2,5s`)**.
- **Retorno após call configurável (`AutoAudioCallGraceSeconds`):** escolha **`0s` (na hora)**, **`1s`**, **`2s`** ou **`5s`** (medidos por relógio real).
- **Volume Master separado por perfil (`AutoAudioRememberProfileVolume`):** salva e restaura automaticamente o volume do **Fone** e da **Caixa** ao alternar.
- **Lista editável de apps de Call (`WatchedVoiceCallProcesses`):** adicione/remova aplicativos como Discord, WhatsApp, Zoom, Telegram, Teams, etc., direto no card (igual à lista de jogos).
- **Botão de atalho rápido Fone ↔ Caixa** no próprio card e integração do **`AutoDuckOnCall`** com a detecção real de microfone.

## [3.1.0] - 2026-12-16

### Adicionado
- **Troca Automática de Áudio (`AutoAudioSwitchService` + `MainWindow.AutoAudio.cs`):** alterna automaticamente entre **Fone (Jogo/Call)** e **Caixa / Padrão** (e opcionalmente o microfone padrão em `eConsole`, `eMultimedia` e `eCommunications`) ao:
  - **Abrir/fechar jogos** configurados na lista editável de processos (`WatchedGameProcesses`, já pré-carregada com 18 jogos populares + suporte a aliases/FiveM e integração opcional com Zefir, usando apenas `CreateToolhelp32Snapshot` somente leitura — 0% risco anti-cheat).
  - **Entrar/sair de calls de voz** (Discord, Discord PTB, Discord Canary, Vesktop, ArmCord, TeamSpeak 3 e TeamSpeak 5) via detecção WASAPI de sessões de captura ativas (`IAudioSessionManager2`), com tolerância de ~5 s para troca de canais sem oscilar o áudio.
- **Safeguards inteligentes & Plug & Play:** opção **"Só voltar p/ caixa se o Mixers trocou"** (respeita se o usuário já estava no headset manualmente), verificação prévia para evitar re-aplicação COM sem necessidade (zero estalo no áudio), respeito a trocas manuais pelo cabeçalho/atalho global até o fim do jogo/call, alerta de perfil Bluetooth Hands-Free (mono), placeholders de dispositivos desconectados, atualização automática Plug & Play e dica de coexistência independente caso também use o Zefir.
- **Unificação do atalho global / bandeja (`ToggleConfiguredOrCycleOutputDevice`):** o atalho global de alternar saída e a opção na bandeja agora alternam diretamente os perfis configurados (Fone ↔ Caixa + Mic opcional) ou ciclam entre saídas disponíveis.

### Corrigido & Melhorado
- **`IPolicyConfig` com `[PreserveSig]` (`AudioService`):** captura HRESULT individual das roles `eConsole`, `eMultimedia` e `eCommunications`.
- **Segurança no shutdown & limite de cache:** check inicial de atualização usa `Dispatcher.BeginInvoke` com guarda `HasShutdownStarted` (`MainWindow.xaml.cs`), e cache de ícones (`IconService`) limitado em 200 entradas.
- **Testes unitários xUnit (`Mixers.Tests`):** 5 novos blocos de testes cobrindo `AutoAudioSwitchService` e persistência case-insensitive de `WatchedGameProcesses`.

## [3.0.0] - 2026-12-16

### Adicionado
- **Visual Windows 11 Fluent Grafite (idêntico ao Zefir):** paleta neutra grafite (`#161619` / `#111114` / `#1C1C21`) com cor 100% sincronizada com a cor de destaque do Windows em tempo real (incluindo cálculo automático de contraste `AccentOnFill`), cabeçalho com emblema `Segoe MDL2 Assets`, subcard de mídia, cards organizados nos Ajustes, toggle para ativar/desativar notificações OSD e **OSD empilhado grafite** com barra lateral colorida por categoria e guarda Direct3D Fullscreen Exclusive.
- **Instalador Oficial do Windows (`Mixers-Setup.exe`):** instalador per-user (Inno Setup em Português, sem precisar de Admin) com atalhos no Menu Iniciar e Área de Trabalho, entrada oficial no **Painel de Controle / Aplicativos Instalados** e desinstalação limpa.
- **Ícone oficial embutido (`Mixers.ico`) & Card "Instalação no Windows":** ícone multi-resolução (16px a 256px) embutido no `Mixers.exe` e `Mixers-Setup.exe`, ícone dinâmico na bandeja acompanhando a cor do SO e card nos Ajustes para instalar/recriar atalhos/desinstalar direto pelo portátil (`InstallationService`).
- **Modularização & CI com Testes Automatizados (`Mixers.Tests` — xUnit):** `MainWindow` modularizado em 3 `partial` classes (`MainWindow.xaml.cs`, `MainWindow.Audio.cs`, `MainWindow.Settings.cs`), suite xUnit rodando automaticamente no GitHub Actions antes do `dotnet publish` e `IA_MEMORY.md` próprio.

### Corrigido
- **Case-insensitive preservado em `SettingsService`:** `SavedAppVolumes`, `SavedAppMutes`, `PinnedApps` e `HiddenApps` agora mantêm `StringComparer.OrdinalIgnoreCase` após `JsonSerializer.Deserialize`.
- **Fim do vazamento de `HICON` em `TrayService`:** ícones clonados com `DestroyIcon` garantido no `finally`.
- **Reabertura na 2ª instância (`App.xaml.cs`):** abrir o Mixers novamente quando já está na bandeja agora abre o painel via `EventWaitHandle`, além de `mixers.log` thread-safe com rotação em 512 KB.
- **Limpeza COM & Remoção de duplicidades (`AudioService` / `MediaInfoService`):** `Marshal.ReleaseComObject` no `IPolicyConfig`, remoção de P/Invokes duplicados e métodos mortos.
- **OSD anti-foco (`OsdWindow`):** `EnsureHandle()` prévio com `WS_EX_NOACTIVATE` + `IsHitTestVisible = false` + guarda FSE.
- **Auto-Update blindado (`UpdateService`):** validação de cabeçalho PE (`"MZ"` + tamanho mínimo) e cache-buster (`NoCache` + `?t=`).
- **Modo Call, Ponte Zefir & Bandeja `--minimized`:** suporte a `Vesktop`, `ArmCord`, `Discord PTB/Canary` e `TeamSpeak 3/5`; ducking do Zefir aplicado também a novos apps de mídia abertos durante o jogo sem travar a UI thread; ícone de mute do microfone sincronizado desde a inicialização minimizada.

## [2.3.1] - 2026-12-03

### Corrigido
- **Fim do travamento do cursor do mouse:** removido o hook global permanente `WH_MOUSE_LL` na inicialização (`TrayService`) — agora só ativa sob demanda enquanto o cursor estiver sobre o ícone da bandeja e desengancha automaticamente em 1,4 s, com despacho assíncrono (`Dispatcher.BeginInvoke`).
- **Fix DWM 144Hz–240Hz / Windows 11:** substituído `ACCENT_ENABLE_ACRYLICBLURBEHIND (4)` por `ACCENT_ENABLE_BLURBEHIND (3)`, eliminando stalls de composição do DWM em janelas WPF transparentes.
- **UI Thread livre em segundo plano:** `WindowEventWatcher` (`SetWinEventHook`) agora só fica ativo enquanto o flyout está visível; `_bgMonitorTimer` (5 s) não faz mais polling COM/WASAPI ocioso quando o Modo Call está desligado; snapshots de processos e `ListOpenApps` executam em `Task.Run` com trava de reentrância.
- **Compatibilidade com anti-cheats (Vanguard/EAC):** `ApplyDesiredStateToNewSession` e `ResolveAppMetadata` agora priorizam `ParseSessionIdentifier` / `QueryFullProcessImageName`, evitando snapshots de processos no callback COM do WASAPI e chamadas `Process.GetProcessById`/`MainModule` em jogos protegidos.

## [2.2.2] - 2026-11-27

### Corrigido
- Sincronização rigorosa com o Windows: removida a listagem de processos fechados em segundo plano/daemons (como `RiotClientServices` e `SnippingTool`), exibindo apenas aplicativos com janela realmente aberta (barra de tarefas/UWP) ou sessão WASAPI de processo vivo.
- Descarte automático de sessões WASAPI `Inactive` zumbis cujo `PID` já encerrou.
- Monitoramento de eventos `EVENT_OBJECT_HIDE`, `EVENT_OBJECT_CLOAKED` e `EVENT_OBJECT_UNCLOAKED` para remover apps instantaneamente ao fechar a janela.

## [2.2.1] - 2026-11-27

### Corrigido
- Botão de Play/Pause no mini controle de mídia agora alterna dinamicamente o ícone (`▶` / `⏸`) e o tooltip de acordo com o estado real de reprodução do Windows (SMTC), com resposta imediata ao clique e ressincronização ao trocar de faixa.

## [2.2.0] - 2026-11-27

### Adicionado
- Descoberta em tempo real de **todos os aplicativos abertos** (`OpenAppsService` + `WindowEventWatcher`), incluindo janelas UWP e apps minimizados na bandeja (Discord, WhatsApp, Spotify, Steam, Riot Client, navegadores etc.).
- Atribuição automática de processo-pai para sessões hospedadas (`msedgewebview2.exe` → **WhatsApp**, `steamwebhelper.exe` → **Steam**).
- Pré-volume e pré-mute síncronos diretamente no evento WASAPI `OnSessionCreated` (aplica volume/mute no 1º milissegundo antes de qualquer pico de som).
- Leitura de ícones oficiais de apps da Microsoft Store/UWP via `AppxManifest.xml`.
- Opção **"Mostrar todos os apps abertos"** em Ajustes.

## [2.1.1] - 2026-11-27

### Corrigido
- Chamada explícita de `AudioSessionManager.RefreshSessions()` para detectar novos aplicativos e novas sessões de áudio imediatamente.
- Eventos nativos WASAPI (`OnSessionCreated` e `IMMNotificationClient`) para reagir em tempo real a novos apps e trocas externas de dispositivo de áudio.
- Monitoramento de todas as saídas de áudio ativas (incluindo dispositivos `Communications`).
- Fallback via `GetSessionIdentifier` para aplicativos elevados (Administrador) e jogos com anti-cheat.
- Barra de rolagem slim automática e altura expandida para visualizar mais aplicativos simultaneamente.

## [2.1.0] - 2026-11-27

### Adicionado
- OSD flutuante discreto ao alterar volume, microfone ou dispositivo de saída.
- Atalho global dedicado para alternar dispositivo de saída de áudio.
- Exibição do título da música atual via Windows SMTC.
- Menu de contexto (botão direito) por aplicativo: fixar no topo, restaurar 100% e ocultar.
- Controle de volume Master pela roda do mouse sobre o ícone na bandeja.
- Filtro **"Mostrar só apps tocando agora"** e opção **"Mostrar na barra de tarefas"**.

## [2.0.2] - 2026-11-27

### Alterado
- Remoção da seção "Ações rápidas" dos Ajustes e do menu da bandeja para simplificar a interface.

## [2.0.1] - 2026-11-27

### Adicionado
- Opção em Ajustes para ligar/desligar o fundo transparente Acrylic.

## [2.0.0] - 2026-11-27

### Adicionado
- Troca de dispositivo de saída com 1 clique direto no cabeçalho.
- Atalho global de mute para microfones + ícone dinâmico na bandeja.
- Modo Call automático (abaixa música/navegador durante chamadas).
- Mini controle de mídia (`⏮ ⏯ ⏭`) e recurso "Lembrar volume por aplicativo".

## [1.0.0] - 2026-11-27

### Adicionado
- Reescrita completa nativa para Windows em **C# + WPF (.NET 8)** com aceleração por GPU, vidro fosco Acrylic real e integração WASAPI via `NAudio.Wasapi`.
