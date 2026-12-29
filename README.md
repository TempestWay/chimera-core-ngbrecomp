# ngbrecomp para Chimera

Não ofereço suporte nem me responsabilizo pelo uso do código.

**Experimental, ainda sem gameplay.** O core inicia o código recompilado de Ninja Gaiden Black USA (5443000D) e mostra onde a execução para. O jogo chega à abertura do primeiro capítulo no Chimera 414da0c9 com Vulkan e responde a Start e A. O renderizador D3D8 usa a ponte Vulkan do miniBox. O mixer DirectSound fornece blocos estéreo de 800 amostras. Os dois analógicos e os botões digitais são enviados à rotina de leitura do controle. Imagem, áudio e controle ainda precisam de validação em jogo. Start + Back avança um vídeo Sofdec em reprodução. As gravações são temporárias e descartadas ao encerrar a sessão.

## Teste

No Chimera Windows x64 de 12/12/2026 (414da0c9), coloque `ngbrecomp.chimeraCore` em `cores`. Em **New Project**, selecione **Ninja Gaiden Black (experimental)** e informe a ISO americana. O carregador verifica o executável e confere os tamanhos e as extremidades de 244 arquivos pelo manifesto de [ngbrecomp](https://github.com/gamboozino/ngbrecomp). A amostragem não detecta danos no meio de arquivos grandes.

Para repetir o teste com o runner de 12/12, execute `./test.ps1 -Iso "caminho da ISO" -Core "caminho do core"`. Cada teste cria um projeto novo em `build` e grava uma captura e a memória da sessão. Use `-Frames 120` para um teste de dois segundos. O teste falha se o core relatar uma interrupção ou se o Vulkan não devolver nenhuma imagem. Um quadro preto ainda pode passar nesse teste.

## Compilação e limites

O Actions compila o código C com o kit miniBox d6750696, testa as operações da memória virtual e gera o artefato ngbrecomp-x86_64. A versão de referência é [ngbrecomp 41f8480b](https://github.com/gamboozino/ngbrecomp/tree/41f8480b08422d0dd35972d912de3fb5ccc0bc51).

Mantenha o repositório privado. A pasta `generated` contém código derivado do executável da cópia do usuário. A ISO, o XBE e os arquivos de mídia ficam fora do Git. O modelo de registradores vem do xboxrecomp e o acesso à memória foi adaptado em `generated/recomp_types.h`.

A tradução gerou 11.370 funções em `generated` e mais 71 em `stock.c`. Para essas 71 rotinas usamos a lógica original em vez das modificações de desktop. O upstream fornece outras 138 implementações para Direct3D, DirectSound e fibras. O gerador também relatou 176 destinos sem função identificada e 181 instruções sem tradução. O teste usa threads cooperativas e um subconjunto das chamadas de kernel.

Integração GPLv3. Fonte Noto Sans Bold sob SIL OFL 1.1.






