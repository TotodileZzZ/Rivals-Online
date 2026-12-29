# TurboRivals (parte usada aqui)

Original: <https://github.com/Turbotoster7/TurboRivals>, licença MIT (arquivo `LICENSE`). Só estão aqui os arquivos que o
servidor usa; o launcher, os documentos e o resto ficam no projeto original.

O que mudamos para os consoles:
- login do PS4/PS5 (`Authentication2`) e nome do perfil do console;
- **código da sessão PSN** da partida: quem hospeda manda (`GameManager.updateGameSession`), o servidor guarda e entrega a quem
  entra (`NotifyGameSessionUpdated`). Sem isso o console que entra fica procurando para sempre;
- espera de 3 s antes de responder ao PC, para dar tempo de o EA App entregar a chave do login (senão dá o erro 80070000);
- registros `[versao]`, `[netinfo]`, `[sessao-psn]` e a ponte UDP opcional (só para diagnóstico).
