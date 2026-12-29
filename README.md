# Rivals-Online: online próprio do Need for Speed Rivals no PC, PS4 e PS5

A EA desligou o online do *Need for Speed Rivals* em 07/10/2025. Aqui estão o servidor e os plugins para voltar a jogar entre
amigos, com **crossplay entre PC, PS4 e PS5**, coisa que o jogo original nunca teve.

> Projeto pessoal, para cópias próprias do jogo e consoles com jailbreak. Não inclui nenhum arquivo do jogo.

## Situação (29/12/2026)

| | PC (EA App) | PS4 (GoldHEN) | PS5 (nexHEN, sem PSN) |
|---|---|---|---|
| Entra no online | ✅ | ✅ | ✅ |
| Hospeda | ✅ | ✅ | ✅ |
| Entra na partida de outro | ✅ | ✅ | ✅ com o PS4 |

Os três juntos na mesma partida: ✅. **Falta testar:** o PS5 entrando na partida do PC, mais de 3 jogadores (o servidor aceita
até 6) e pela internet com VPN (ZeroTier).

**Versões:** PC 1.4 (EA App, 64 bits) e CUSA00113 com a atualização **1.03**. Na 1.00 o plugin dos consoles não faz nada.

## 1. Servidor (Windows ou Linux)
Só precisa de Python 3.10 ou mais novo, sem instalar mais nada.
```
python servidor/nfsr_server.py --public-ip IP_DO_SERVIDOR --nucleus-port 17443
```
Na primeira vez ele cria os próprios certificados em `servidor/pki`. O progresso fica em `servidor/dados`.

| Porta | Para quê |
|---|---|
| TCP 42127 e 14219 | encontrar o servidor, login e partidas |
| TCP 17443 | login dos consoles (443 se não usar `--nucleus-port`) |
| TCP e UDP 17502, UDP 17503 | teste de conexão |

Para ligar sozinho no Linux, use `servidor/servico/rivals.service` (troque `IP_DO_SERVIDOR`). O servidor só junta os jogadores:
o jogo em si vai **direto** de um para o outro, por UDP **3659** e **6000**.

## 2. PS4 e PS5
1. `NFSR-Plugin.prx` em `/data/GoldHEN/plugins/`.
2. `config/consoles/server.txt` e `conta.txt` em `/data/GoldHEN/NFSR/`.
   - `server.txt`: `IP 17443` (o número é a porta do login; sem ele, usa a 443).
   - `conta.txt`: um texto diferente em cada console.
3. Ligue o plugin para o jogo `CUSA00113`:
   - **PS4:** em `/data/GoldHEN/plugins.ini`, seção `[CUSA00113]`, a linha `/data/GoldHEN/plugins/NFSR-Plugin.prx`.
   - **PS5:** pelo toolbox do nexHEN, com autoload.
4. **PS4 com PSN de verdade:** crie também um `so_dns.txt` nessa pasta. **PS5 sem PSN:** não crie.

Não precisa mudar o DNS do console. O nome no jogo é o do perfil do console (ou o de um `nome.txt`). O que o plugin fez fica em
`/data/GoldHEN/NFSR/debug.txt`.

## 3. PC
1. Baixe o [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) de **64 bits** e ponha na pasta do jogo como
   **`dinput8.dll`**.
2. Ponha também a pasta `scripts` (de `config/pc`) com o `Rivals-Online.asi` dentro.
3. Escreva o IP do servidor em `scripts/server.txt`.
4. Abra o jogo pelo botão **Jogar do EA App**, com a conta logada.

Não precisa mexer no `hosts` nem nas opções do EA App. Para desfazer, apague `dinput8.dll` e `scripts`. **Não apague a pasta
`Update`**, que é do jogo; o `global.ini` existe para o loader não confundir essa pasta com a dele.

**`versao.txt`:** o PC 1.4 se apresenta como 591487325 e os consoles como 491487325, e quem hospeda recusa número diferente. O
plugin faz o PC usar o dos consoles. Quem joga só entre PCs sem esse plugin deve apagar o arquivo.

**Save do PC:** o jogo abre o save com o número que o servidor der à conta. Para usar o save de carreira antigo, ponha no
`servidor/dados/players.json` uma entrada `"ea:NUMERO_DO_SAVE"` com `uid`, `persona` e `user` (o número da conta EA). Faça uma cópia da
pasta de saves antes.

## Compilar
- **Consoles:** `tools/build.sh` (OpenOrbis, SDK de plugins do GoldHEN e LLVM; aponte `NFSR_DEPS` para a pasta que tem `deps`).
- **PC:** `tools/build_pc.sh` (LLVM e as bibliotecas do Visual Studio).
- **Testes:** `tools/teste_sessao_psn.py` e, com o servidor ligado, `tools/testa_servidor.py IP 17443`.

## Se der problema
| O que aparece | Causa provável |
|---|---|
| PC: "Você precisa se conectar ao Origin" (80070000) | EA App sem conta logada, ou a chave demorou: tente de novo |
| Um não encontra o outro | firewall bloqueando UDP 3659/6000, ou um deles em outro servidor |
| Entra e sai depois de uns 50 s | versões de rede diferentes: confira o `versao.txt` e o `[versao] GVER=` no servidor |
| Console não muda nada | jogo sem a atualização 1.03, ou plugin desligado |

Para gravar os pacotes no PC, crie `scripts/diag.txt` e leia com `tools/le_pacotes.py`. Não publique essas gravações.

## Créditos
- [TurboRivals](https://github.com/Turbotoster7/TurboRivals), de Turbotoster7 (MIT): a base do servidor. Mudanças em
  `terceiros/TurboRivals/MUDANCAS.md`.
- OpenOrbis, GoldHEN Plugins SDK e Ultimate ASI Loader.
- Consoles, crossplay e plugins: TotodileZ.
