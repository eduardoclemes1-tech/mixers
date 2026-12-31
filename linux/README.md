# 🎚️ Mixers — Gerenciador de Volume por Aplicativo para Linux (v3.2.1)

Port nativo para **Linux (PipeWire / PulseAudio)** do [eduardoclemes1-tech/mixers](https://github.com/eduardoclemes1-tech/mixers) — feito em **C++20 + Qt 6 + `libpulse` (`pa_threaded_mainloop`) + MPRIS2/D-Bus + X11/Wayland**, mantendo **100% de paridade visual e funcional** com a versão Windows 11 Fluent Grafite v3.2.1.

## ✨ Recursos

- **Visual Fluent Grafite dinâmico**: paleta grafite fiel ao Windows Mixers, sincronizada automaticamente com a cor de destaque do sistema (`org.freedesktop.portal.Settings` / `kdeglobals` / fallback `#0078D4`), opção de vidro transparente e opacidade ajustável (65%–100%).
- **Controle por aplicativo em tempo real (PipeWire / PulseAudio)**: detecta apps tocando áudio e apps GUI abertos (X11 `_NET_CLIENT_LIST` + processos `.desktop` no Wayland, incluindo **Wine/Proton**), aplica **pré-volume e pré-mute** ao criar o stream, e resolve helpers (`steamwebhelper`, `msedgewebview2`, `qtwebengineprocess`, `wine64-preloader`, etc.).
- **Sliders estilo EarTrumpet**: trilha fina de 2px, medidor de pico ao vivo integrado (`PA_STREAM_PEAK_DETECT` desativado automaticamente quando oculto = 0% CPU), pílula vertical slim, scroll do mouse (`±4%`) e menu de contexto (Fixar no topo, Restaurar 100%, Ocultar aplicativo).
- **Microfones & Medidor de Voz**: ganho, mute individual, botão **`Testar`**, medidor colorido (`Silêncio`, `Baixo`, `Ideal`, `Alto!`, `Mutado`) e atalho global para mutar todos os microfones.
- **Troca de Saída em 1 clique & Troca Automática de Áudio**: alterne Fone ↔ Caixa (+ microfone opcional) ao abrir jogos (incluindo jogos Wine/Proton) ou entrar em calls no **Discord / Vesktop / ArmCord / TeamSpeak**, com tempo de espera configurável (`0s`/`1s`/`2s`/`5s`), velocidade de resposta (`0,5s`/`1,5s`/`2,5s`), volume Master separado Fone/Caixa, respeito a override manual e aviso Bluetooth Hands-Free.
- **Mini controle de mídia (MPRIS2) & Modo Call**: exibe `Artista — Música` com `⏮ ⏯ ⏭` e abaixa música/navegadores automaticamente durante chamadas (20%).
- **OSD flutuante empilhável**: até 3 notificações grafite click-through e sem roubar foco.
- **Bandeja dinâmica (StatusNotifierItem / XEmbed)**: ícone circular dinâmico para mudo de som/mic, scroll sobre o ícone para volume Master e menu completo.
- **Instalação sem `sudo`**: instala em `~/.local/bin/mixers`, Menu de Aplicativos, Área de Trabalho e Autostart XDG.
- **Auto-update**: verifica novas versões diretamente na API do GitHub Releases.

## 🛠️ Pré-requisitos

No **Arch / CachyOS**:
```bash
sudo pacman -S --needed base-devel qt6-base libpulse libx11 pkgconf
```

## 🚀 Como compilar, testar e instalar

```bash
# Compilar
make all

# Executar testes automatizados (Qt6Test)
make test

# Executar em modo desenvolvimento
make run

# Instalar para o usuário (~/.local/bin, Menu, Área de Trabalho)
make install

# Desinstalar
make uninstall
```

Também há suporte a CMake (`CMakeLists.txt`).

## 💻 Flags de linha de comando

| Flag | Função |
|---|---|
| `--minimized` | Inicia minimizado na bandeja do sistema |
| `--toggle` | Alterna a exibição do painel (instância única via IPC) |
| `--toggle-mic` | Muta/desmuta todos os microfones |
| `--cycle-output` | Alterna Fone ↔ Caixa (ou próxima saída) |
| `--probe` | Diagnostica conexão PipeWire/PulseAudio, dispositivos e streams |
| `--version` | Exibe a versão |
| `--uninstall` | Desinstala o Mixers (use `--quiet` para modo silencioso) |
| `--help` | Exibe ajuda |

## ⌨️ Notas sobre Wayland e X11

- No **X11**, atalhos globais usam `XGrabKey` nativo.
- No **Wayland**, o Mixers tenta registrar via `org.freedesktop.portal.GlobalShortcuts` (quando suportado pelo compositor) e também disponibiliza os comandos `--toggle`, `--toggle-mic` e `--cycle-output` para você vincular diretamente nas configurações de atalho do seu compositor (Hyprland, Sway, Umbriel, KDE, GNOME).
- Para arrastar o painel no Wayland, basta arrastar pelo cabeçalho superior.

## 📄 Licença

MIT — veja [LICENSE](LICENSE).
