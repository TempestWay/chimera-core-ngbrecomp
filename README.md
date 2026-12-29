# ngbrecomp para Chimera

Não ofereço suporte nem me responsabilizo pelo uso do código.

**Versão alfa com gameplay confirmado no início do Capítulo 1.** O core inicia o código recompilado de Ninja Gaiden Black USA (5443000D) e mostra onde a execução para. No Chimera 414da0c9 com Vulkan, o teste de 3.500 quadros passou pelo menu e entrou em The Way of the Ninja. As capturas dos quadros 3120 e 3499 mostram corrida com o analógico esquerdo e ataque com X. O renderizador D3D8 usa a ponte Vulkan do miniBox. O mixer DirectSound fornece blocos estéreo de 800 amostras. Os dois analógicos e os botões digitais são enviados à rotina de leitura do controle. O teste detectou amostras de áudio no quadro 344. A qualidade do som, o desempenho em tempo real, a estabilidade ao longo do jogo e os demais capítulos ainda precisam de validação. Start + Back avança um vídeo Sofdec em reprodução.

## Saves para TAS

1. Grave no jogo e aguarde o fim da escrita. Use **Game → Export Save Data…** para guardar o ZIP em disco. O save pode conter apenas configurações se nenhum progresso foi gravado.
2. Em **New Project**, selecione a ISO e informe o ZIP em **Save Data (optional)** antes de iniciar. Também é possível selecionar o arquivo `5443000D.ngbs` extraído. Deixe o campo vazio para começar sem save.
3. Guarde a entrada original junto com o projeto. O Chimera identifica o save pelo conteúdo. Para continuar de outro ponto, exporte com outro nome e use a nova entrada em outro projeto.

O core guarda os volumes T e U do título na memória da sessão. A exportação inclui até 96 entradas entre diretórios e arquivos, com até 512 KiB por arquivo. O cache Z fica fora. A exportação manual preserva os dados do jogo. O projeto e os estados do emulador são separados. O core continua marcado como experimental e sem garantia de determinismo.

## Teste

No Chimera Windows x64 de 12/12/2026 (414da0c9), coloque `ngbrecomp.chimeraCore` em `cores`. Em **New Project**, selecione **Ninja Gaiden Black (experimental)** e informe a ISO americana. O carregador verifica o executável e confere os tamanhos e as extremidades de 244 arquivos pelo manifesto de [ngbrecomp](https://github.com/gamboozino/ngbrecomp). A amostragem não detecta danos no meio de arquivos grandes.

Para repetir o teste com o runner de 12/12, execute `./test.ps1 -Iso "caminho da ISO" -Core "caminho do core"`. Cada teste cria um projeto novo em `build` e grava uma captura e a memória da sessão. Use `-Frames 120` para um teste de dois segundos. O teste falha se o core relatar uma interrupção ou se o Vulkan não devolver nenhuma imagem. Um quadro preto ainda pode passar nesse teste.

Para repetir a sequência do Capítulo 1, use o roteiro de controle em `tests/chapter1.txt` com o argumento `--movie` do chimera-run ao criar o projeto. Execute 3.500 quadros com `--gpu`. A sequência começa sem dados salvos e usa Start + Back no prólogo. A posição exata dos eventos pode variar. A compilação testada veio do [Actions 52628443267](https://github.com/TempestWay/chimera-core-ngbrecomp/actions/runs/52628443267), commit `30ed72e`.

## Verificação de TAS

Os dois testes usam os parâmetros `-Iso` e `-Core` de `test.ps1` e criam projetos isolados em `build`.

- `test-saves.ps1` exporta o arquivo após 620 quadros, monta o ZIP em um novo projeto e compara duas execuções de 120 quadros. O jogo leu `T:/system.dat`. O teste com dados sintéticos da CI cobre um diretório em U e um arquivo de 512 KiB. Ainda falta validar uma gravação de progresso em uma estátua.
- `test-state.ps1` salva após o quadro de índice 3199 e restaura em outro processo com as entradas seguintes. O runner 414da0c9 começa a ler o roteiro na primeira linha ao carregar um estado. Por isso o segundo projeto usa o trecho a partir do índice 3200. O core recria o dispositivo Vulkan ao mudar de contexto. A RAM, a captura e o arquivo de save coincidiram ao fim dos 300 quadros seguintes. Isso não testa todos os quadros intermediários, o áudio ou uma sequência longa de cargas.

## Compilação e limites

O Actions compila o código C com o kit miniBox d6750696, testa as operações da memória virtual e gera o artefato ngbrecomp-x86_64. A versão de referência é [ngbrecomp 41f8480b](https://github.com/gamboozino/ngbrecomp/tree/41f8480b08422d0dd35972d912de3fb5ccc0bc51).

Mantenha o repositório privado. A pasta `generated` contém código derivado do executável da cópia do usuário. A ISO, o XBE e os arquivos de mídia ficam fora do Git. O modelo de registradores vem do xboxrecomp e o acesso à memória foi adaptado em `generated/recomp_types.h`.

A tradução gerou 11.370 funções em `generated` e mais 71 em `stock.c`. As 71 rotinas usam a lógica do disco, com a opção de avançar vídeos implementada no leitor de estado do Sofdec. O upstream fornece outras 138 implementações para Direct3D, DirectSound e fibras. O gerador também relatou 176 destinos sem função identificada e 181 instruções sem tradução. O teste usa threads cooperativas e um subconjunto das chamadas de kernel.

Integração GPLv3. Fonte Noto Sans Bold sob SIL OFL 1.1.
