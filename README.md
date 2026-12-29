# ngbrecomp para Chimera

Não ofereço suporte nem me responsabilizo pelo uso do código.

Protótipo de diagnóstico para Ninja Gaiden Black USA (5443000D). Ainda não executa o jogo.

O GitHub Actions compila o carregador miniBox e empacota `ngbrecomp.chimeraCore`. Em New Project, selecione Ninja Gaiden Black (disc diagnostics) e indique sua ISO. O core usa a verificação de default.xbe e o manifesto de [ngbrecomp](https://github.com/gamboozino/ngbrecomp), confere os tamanhos e amostras dos arquivos e carrega as seções de inicialização na RAM. A verificação por amostragem não cobre corrupção no meio dos arquivos grandes.

Faltam a integração do código recompilado, do kernel Xbox, do vídeo Vulkan, do áudio e dos controles com o miniBox. Nenhum dado do disco é distribuído.

Alvo de teste Windows x64, Chimera 414da0c9. Licença GPLv3. Fonte Noto Sans Bold sob SIL OFL 1.1.
