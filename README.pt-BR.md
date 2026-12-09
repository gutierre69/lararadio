# LaraRadio

[🇺🇸 English](README.md) | [🇪🇸 Español](README.es.md)

O LaraRadio é um software de automação de rádio leve e eficiente para Linux.

---

## Visão Geral

Projetado com foco em engenharia prática:

- Baixo consumo de CPU e memória
- Execução nativa em Linux
- Reprodução de áudio previsível
- Arquitetura modular

---

## Tecnologias

### C++

- Alta performance
- Controle de memória
- Baixa latência

### Qt 6

- Interface nativa
- Arquitetura orientada a eventos
- Separação clara entre UI e lógica

### FFmpeg

- Suporte a múltiplos formatos
- Estável e consolidado
- Compatível com streaming

---

## Build

### Requisitos

- GCC 11+ ou Clang
- CMake 3.16+
- Qt 6.8+ (Quick, Widgets, Multimedia, MultimediaWidgets)
- TagLib
- Suporte FFmpeg em tempo de execução para o Qt Multimedia

### Ubuntu

```bash
sudo apt update
sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-declarative-dev qt6-multimedia-dev libtag1-dev ffmpeg
```

Se a sua versão do Ubuntu não fornecer Qt 6.8 ou superior, instale o Qt pelo instalador oficial e garanta que o CMake encontre essa instalação.

### Compilação

```bash
git clone https://github.com/gutierre69/lararadio.git
cd lararadio

mkdir build
cd build

cmake ..
cmake --build . -j$(nproc)
```

### Execução

```bash
./appLaraRadio
```

---

## Atalhos de teclado

| Tecla | Ação |
| --- | --- |
| `Espaço` | Reproduzir / parar |
| `Enter` | Reproduzir a faixa destacada na playlist; fora dela, reproduzir/retomar |
| `P` | Pausar / retomar (alterna) |
| `S` | Parar |
| `N` | Próxima faixa; na última, para a playlist |
| `R` | Iniciar / parar a gravação da sessão (alterna) |
| `T` / `F8` | Ligar/desligar microfone |
| `Alt+→` | Adicionar à playlist a faixa selecionada em Músicas ou Vinhetas |
| `Del` | Remover o item da playlist ou limpar a cartucheira em foco |
| `Ctrl+X` / `Ctrl+C` / `Ctrl+V` | Recortar / copiar / colar na região em foco |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Desfazer / refazer |
| `Ctrl+D` | Duplicar itens selecionados da playlist |
| `Ctrl+A` | Selecionar tudo na região em foco |
| `F5` | Atualizar as listas de arquivos |
| `1`–`9` e `0` | Tocar/parar as cartucheiras 1–9 e 10 (`0` = cartucheira 10) |
| `F3` | Ir para vinhetas e comerciais |
| `F4` | Ir para músicas |
| `F6` | Ir para playlist |
| `F9` | Ir para a cartucheira (setas navegam pelos slots) |
| `Ctrl+O` | Ler playlist |
| `Ctrl+S` | Salvar playlist |
| `Ctrl+N` | Limpar playlist |
| `Ctrl+Q` | Sair |
| `Ctrl+,` | Configurações |
| `Alt+F10` | Maximizar / restaurar a janela |
| `F11` | Entrar / sair da tela cheia |
| `F1` | Tutorial (já existente) |

Os atalhos de reprodução também aparecem no menu **Reprodução**. Com uma faixa selecionada em Músicas ou Vinhetas, `Alt+→` faz o mesmo que o botão Adicionar e funciona mesmo com o foco na lista; `Del` remove o item selecionado na playlist ou limpa a cartucheira em foco. Na playlist, `Enter` toca a faixa destacada pelas setas, e `N` para a reprodução ao passar da última faixa, em vez de voltar para a primeira.

A janela é redimensionável e a interface inteira escala proporcionalmente. Use **Exibir > Maximizar/Restaurar** (`Alt+F10`) ou **Tela cheia** (`F11`); o botão Maximizar da barra de título e o duplo clique também funcionam. O tamanho e o estado da janela são lembrados entre execuções.

### Edição, área de transferência e envio

- As listas **Músicas**, **Vinhetas**, **Playlist** e **Cartucheira** têm menu de contexto (clique com o botão direito) com **Recortar**, **Copiar**, **Colar**, **Duplicar**, **Excluir** e **Enviar para**.
- A área de transferência é interna: copiar/recortar itens da playlist ou de uma cartucheira não altera os arquivos no disco.
- Use `Ctrl`/`Shift` + clique para selecionar vários itens. `Ctrl+A` seleciona tudo na região em foco.
- **Enviar para → Playlist** oferece **Início**, **Após o selecionado**, **Fim** e **Como próximo**.
- **Enviar para → Cartucheira** preenche os slots de 1 a 10 a partir do slot escolhido. O submenu fica sempre habilitado e lista os 10 slots; se a seleção for uma pasta, os áudios dela preenchem os slots seguintes. Se houver áudio nos slots de destino, uma única confirmação pede a substituição.
- Ao enviar para a cartucheira com um slot em foco, esse slot é o destino e a seleção feita em Músicas/Vinhetas/Playlist continua sendo a origem; sem slot em foco, o app abre o seletor de slot inicial.
- Itens da playlist e slots da cartucheira têm desfazer/refazer (`Ctrl+Z` / `Ctrl+Shift+Z`).

A movimentação automática de arquivos no disco e a atualização de referências ao mover um arquivo ficam para uma fase posterior; nesta fase, copiar/recortar/colar atua apenas sobre as listas internas.

O `Tab` percorre as regiões na ordem lógica: Músicas → Vinhetas e comerciais → ações da playlist → Playlist → transporte/microfone → controles → cartucheiras. `Shift+Tab` percorre no sentido inverso.

Na cartucheira, o `Tab` entra uma única vez: use `←`/`→` (ou `↑`/`↓`) para escolher a cartucheira, `Home`/`End` para a primeira/última e `Espaço`/`Enter` para tocar/parar. `Tab`/`Shift+Tab` saem da cartucheira para a região seguinte/anterior.

Quando o foco está em um botão, `Espaço` e `Enter` acionam **aquele botão** — o atalho global não intercepta a tecla. Fora dos botões, `Espaço` continua reproduzindo/parando e `Enter` reproduzindo/retomando.

## Gravação da sessão

- Pressione `R` para iniciar e parar a gravação, ou use **Sessão > Iniciar gravação**. O `R` funciona como alternância, no estilo do Audacity: a mesma tecla inicia e para a gravação.
- O gravador salva a **saída do LaraRadio** (música, hora certa e cartucheira) em WAV, somando as fontes que estão tocando.
- A **voz do microfone** também é gravada, quando **Incluir microfone** está marcado em **Configurações > Gravação da sessão**. A captura usa o dispositivo escolhido no campo **Dispositivo** (ou o padrão do sistema) e só entra no WAV enquanto o microfone está ligado (`T`/`F8`); com o microfone desligado, o áudio é descartado, como o operador ouve. Se o dispositivo falhar, a gravação continua sem voz e o erro é registrado no CSV e anunciado.
- O áudio é gravado em blocos de 60 minutos por padrão (sufixo `_parteNN`); cada bloco é um WAV válido. A duração do bloco, a taxa de amostragem (44,1/48 kHz), os canais (mono/estéreo), o espaço livre mínimo, a opção de microfone e o dispositivo de entrada são configurados em **Configurações > Gravação da sessão**. Entradas com taxa diferente da gravação são reamostradas para o WAV.
- Um log CSV (`data_hora;evento;detalhes`, UTF-8 com BOM) registra o início e o fim da sessão, faixas/artistas, eventos de reprodução, microfone, cartucheira, hora certa e erros.
- A janela mostra um indicador acessível **● Gravando HH:MM:SS** enquanto a gravação está ativa.
- Marque **Iniciar a gravação no primeiro play** para armar o gravador: ele começa sozinho na primeira reprodução e termina ao fechar o LaraRadio. Fechar o programa sempre finaliza uma gravação ativa.
- O espaço livre em disco é verificado antes e durante a sessão. Se o espaço acabar ou houver falha de gravação, o erro é anunciado e a gravação é encerrada.
- A gravação mantém a música e a voz alinhadas mesmo quando a interface fica ocupada: se o processo de gravação atrasa, o silêncio não é inserido antes dos buffers que já estavam na fila, e o microfone não perde quadros quando seus blocos são menores que os da música. A gravação acompanha a duração real da sessão registrada no CSV.

> **Nota de validação:** a gravação foi testada com a suíte automatizada e uma sessão real curta. Recomenda-se validar sessões longas (1–2 horas), diferentes microfones e taxas, troca de dispositivo e o uso com leitor de tela antes de tratá-la como estável. Veja a seção 9.3 do relatório.

- Use **Sessão > Abrir pasta de gravações** (também disponível nas Configurações) para abrir a pasta de destino. A pasta padrão é `~/LaraRadio/gravacoes`.

## Acessibilidade

- Botões só com ícone têm nome e descrição acessíveis (`accessibleName` / `accessibleDescription`), então leitores de tela (Orca, NVDA) anunciam **Reproduzir**, **Parar**, **Próxima faixa**, **Microfone** etc. em vez de apenas "botão".
- Os botões também têm `toolTip` com a função e o atalho correspondente.
- As listas (Músicas, Vinhetas e comerciais, Playlist), os sliders e os displays têm nome e descrição acessíveis.
- O indicador de gravação e o menu **Sessão** são acessíveis; o início, a parada e a troca de bloco da gravação são anunciados para leitores de tela.
- As cartucheiras são anunciadas como **Cartucheira 1** … **Cartucheira 10**.
- Os medidores de VU são identificados por canal (esquerdo/direito).
- No diálogo de **Configurações**, os campos de caminho e de tempo têm nome acessível, os botões de pasta são anunciados pela função e os rótulos estão associados aos campos (`buddy`). A opção **Incluir microfone** e o campo **Dispositivo** também têm nome e descrição acessíveis; o seletor de dispositivo é desabilitado quando não há entrada de áudio. Os botões de pasta usam o ícone empacotado (não dependem do tema do sistema), mostram foco visível e abrem o seletor com `Enter` ou `Espaço`.
- A ordem de foco do `Tab` é lógica e os displays somente-leitura ficam fora da navegação.

---

## Distribuição

- AppImage
- Flatpak (futuro)

### AppImage sem `libfuse2`

O runtime type2 do AppImage usa o helper `fusermount` (libfuse2) para montar a imagem. Em distribuições que só fornecem FUSE 3, isso pode gerar o aviso de instalação da biblioteca. Duas formas de evitar:

```bash
# Sem montagem: extrai e executa (não precisa de libfuse2)
APPIMAGE_EXTRACT_AND_RUN=1 ./LaraRadio-atalhos-teste.AppImage

# Ou use o launcher incluído, que faz isso automaticamente quando necessário
./LaraRadio-atalhos-teste.sh
```

Para manter a montagem nativa (inicialização mais rápida), instale `libfuse2` (Ubuntu 22.04) ou `libfuse2t64` (Ubuntu 24.04+/Debian 13+).

---

## Contribuição

- Correção de bugs
- Melhorias de performance
- Interface
- Funcionalidades

---

## Site

https://lararadio.com
