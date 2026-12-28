# Changelog

## v1.3.0 (2026-12-27): agentes adaptativos

- **Simulação sem rede** (`server/host/sim`): o núcleo do jogo roda direto, sem WebSocket e sem esperar o relógio, e 1 hora de jogo passa em uns 5 s. Capitães de teste falam com o jogo pelas mesmas mensagens do cliente, e a cada minuto sai uma linha no CSV com a economia, os NPCs e os piratas. Mesma semente, mesmo resultado. Os capitães podem pescar longe (9º argumento), e no fim o `sim` diz quem afundou eles
- **Cérebro comum** (`brain.c`): um bandido multibraço ε-guloso, em inteiros e com o sorteio próprio, que os NPCs, os piratas e os bosses usam. Tem teste (`test_brain`)
- **Pescadores NPC**: barcos de verdade, com as mesmas regras de quem joga, que moram no porto ou nas vilas perto de gente. Cada um escolhe a estratégia da viagem (perto de casa, caçar cardume, estoque cheio ou vender na vila) pelo lucro por minuto. Desviam de água-viva e voltam para casa quando um bicho ou pirata caça eles. O cliente desenha o NPC de outra cor, com a estratégia de perto
- **Quadro de favores**: entrega, escolta e socorro, com a recompensa em garantia, prazo e reputação. Os NPCs aceitam as entregas que ninguém pegou
- **Procura dos balcões**: a cada 10 min, cada balcão ajusta o quanto paga por espécie pelo que recebeu, e a pressão de venda escorre para os balcões vizinhos
- **Bosses adaptativos**: cada golpe é avisado antes (o cliente desenha onde vai bater), abaixo de metade da vida entra a fase 2 com um golpe a mais, e um cérebro por tipo de boss escolhe o golpe pelo que funcionou contra a turma, de uma aparição para a outra
- **Bichos novos**, cada um no seu bioma:
  - boto-cinza (`n`, Baía, Mangue e Arquipélago): nada junto, deixa a pesca 50% melhor e espanta tubarão; atirar num deixa os botos bravos, e matar um dá multa e tira reputação
  - água-viva (`*`, mar aberto): manchas que boiam com a corrente, queimam e deixam o barco lento
  - barracuda (`-`, Recife, Arquipélago e mar aberto): cardumes que roubam peixe do porão
  - jacaré (`=`, raso do Mangue): espera parado e dá o bote
  - orca (`M`, Abismo): caça tubarão e barco ferido, e foge quando está ferida
- **Piratas**: barcos vermelhos com canhão, que aparecem para quem está longe do porto. Escolhem a presa (a mais rica, a mais fraca ou a mais sozinha) com um cérebro só para todos, afundam, levam a bag da presa e fogem feridos. Afundar um paga $80 e deixa o saque boiando
- **Movimento contínuo**: a posição do barco vai em 1/256 de célula e a proa é um ângulo, com leme e acelerador. As setas continuam funcionando, e o `C_STEER` dirige como num barco de verdade (para robôs e para a v1.4). O cliente desliza o barco e a câmera entre as células
- **Sons** novos: queimadura, bote, barracuda roubando, sopro do boto, e o aviso de orca e de pirata à vista
- **Painel dos agentes**: no servidor do PC, `/painel` mostra o que cada boss, os piratas e cada pescador NPC aprenderam, com as médias e quantas vezes cada escolha foi testada. O JSON sai em `/agentes`
- **Balanceamento pela simulação** (8 capitães sem arma, de 3 a 16 sementes, perto do porto e a até 250 células dele):
  - a orca só caça barco com menos de 60% da vida (ou quem atirou nela): antes ela afundava até 34 capitães, agora 9
  - o tubarão só caça barco com menos de 75% da vida (antes, menos de 120 de vida, e o barco de fábrica tem 100): em 16 sementes perto do porto, os capitães afundados por tubarão caíram um terço e os pescadores NPC afundados, de 677 para 184
  - a barracuda ficou mais forte: cardumes de 4 a 6 (eram 3 a 5), mais cardumes (3 no Recife, 2 no Arquipélago e agora 1 no Mar aberto), vê de 18 células (eram 12) e cada uma rouba até 5 peixes (eram 3). Um cardume leva uns 28 peixes de um barco parado e uns 6 de quem foge logo; no sim, os peixes roubados passaram de 42 para 256 em 16 rodadas de 1 h com 8 capitães perto do porto
  - os NPCs de vila deixam os últimos 4 slots livres: numa das sementes as vilas ocupavam todos e nenhum pirata nascia
  - o barco do pirata é um nível acima do de fábrica (vela, casco e leme 1): antes os tubarões afundavam quase todos os piratas e eles não alcançavam ninguém
- **Robôs** (`bots`): no fim, mostram quem afundou os robôs (piratas, bichos, bosses ou gente) e quantos peixes as barracudas roubaram
- Testes novos: `test_brain`, `test_favors`, `test_market`, `test_boss`, `test_mobs`, `test_steer` e `test_pirates`
- Protocolo versão 18 (era 11 na v1.2): o tipo e a estratégia do barco no `S_PLAYER` (NPC e pirata), o quadro de favores, os golpes dos bosses no `S_STATE`, os bichos 2 a 6, a posição fracionada e a proa no `S_STATE`, o `C_STEER` e os eventos 49 a 57
- Os perfis da v1.2 continuam valendo: a reputação e a garantia dos favores entraram no fim do `profile_t`

## v1.2.0 (2026-11-14): mapa procedural

- **Mundo de 65536 × 65536**, gerado pela semente dos dois lados e só onde tem barco perto. O servidor guarda o mar em chunks de 64 × 64 e o cliente guarda os que viu por último. O minimapa e o mapa grande andam junto com o barco
- **Biomas** em regiões de 128 × 128: Baía em volta do porto, depois Mangue, Arquipélago, Mar aberto, Recife e Abismo. Quanto mais longe do porto, mais mar aberto e abismo. Canais entre as regiões garantem que dá para chegar em todo lugar perto do porto
- **Peixe por bioma:** cada bioma puxa algumas espécies (mais camarão e caranguejo no Mangue, mais atum no Mar aberto, mais lula-gigante no Abismo). O estoque de peixe só existe nas regiões que alguém pescou, então o mapa grande não pesa na memória
- **Mar cheio em volta de cada barco:** cada capitão tem uns 30 cardumes e de 2 a 8 tubarões em volta (menos no Abismo e na Baía, mais no Recife), nascendo fora da tela e sumindo quando ficam longe. Com os jogadores espalhados, ninguém fica com o mar vazio
- **Vilas e sereias por região:** vilas em 1 de cada 3 regiões de Mangue ou Arquipélago, sereias em 1 de cada 2 de Recife. Elas só aparecem no mapa quando estão na tela do barco, então o mapa se descobre navegando. O porto e o forte continuam no mesmo lugar
- **Waypoints:** com o mapa grande aberto (M), um clique marca um ponto (até 8) e um clique em cima apaga. As teclas 1 a 8 escolhem qual seguir, e o HUD mostra a distância e a direção. Ficam salvos no perfil, e só o dono vê
- **Um mercado por balcão:** o porto e cada vila têm preços próprios. Peixe que sobra no bioma do balcão vale menos ali, e peixe raro vale mais (de 70% a 150% do preço base), e isso anda um pouco a cada 10 minutos. Vender muito num balcão derruba o preço dele, e um pouco do efeito escorre para os balcões a menos de 512 células. O painel mostra os preços do balcão mais perto
- **Robôs exploradores:** metade dos robôs do `bots.exe` navega reto para longe do porto, para testar o mundo grande, e o relatório mostra o mais longe que um robô chegou
- `mapa.exe` (no `server\host\build.bat`) desenha uma janela do mapa em BMP com os biomas, e o `test_mapa.exe` confere em 201 sementes que o mar em volta do porto e o mar distante são navegáveis
- Protocolo versão 11: o `S_WELCOME` leva a largura, a altura e o checksum de 8 regiões de teste. Também entram `C_WAYPOINT`, `S_WAYPOINTS` e o número do balcão no `S_PRICES`
- Os perfis da v1.1 continuam valendo. O `profile_t` ganhou `map_version` e os waypoints no fim, e quem estava no mapa antigo volta ao porto
- O servidor não roda mais no ESP32: o mundo grande precisa de mais memória. A v1.1 é a última versão que roda lá

## v1.1.0 (2026-11-11): comércio

- **Forte do armeiro** (`A`), numa ilha a uns 40 a 90 células do porto, sempre no mesmo lugar para a mesma semente, com zona segura em volta. **F** abre a loja: Arpão, Mosquete e Canhão leve, cada um em comum ou raro ($40/$400, $120/$1.000, $300/$2.400). A raridade é garantida, os afixos e os números saem sorteados como num baú, e só cobra se couber na bolsa. Longe dele, **F** diz para que lado e a quantas células ele fica
- **Mascate** (`K`) no cais de cada vila, também na tecla **F**:
  - 2 itens **épicos já encantados** (+1 ou +2), de qualquer tipo menos as armas dos bosses, a $40.000 mais $15.000 por nível de encanto. Só tem um de cada: quem comprar primeiro leva
  - Uma **encomenda** de peixe (uns $300 em peixe, de uma espécie que não está saturada no mercado). **G** entrega: paga o dobro do preço do mercado **na hora da entrega**, mais um baú, e a entrega derruba o preço como uma venda. Cada capitão entrega uma vez por catálogo
  - O catálogo de todas as vilas troca junto a **cada 30 minutos**, com aviso para todos, e a banca mostra a contagem
- Compras e entregas descontam o dinheiro e atualizam o ranking na hora
- O mecânico usa a mesma função nova das lojas (`item_in_rarity`) para sortear o item que sai; para o jogador nada muda
- Protocolo versão 10: `C_BUY`, `C_DELIVER`, a mensagem `S_CATALOG`, o bit 7 do `S_STATE` (no forte), a marca 6 (forte) e os eventos 43 a 48
- Os perfis da v1.0 continuam valendo, porque o `profile_t` não mudou. O catálogo dos mascates não é salvo: se o servidor reiniciar, sai um novo
- A partir desta versão, o servidor não precisa mais caber no ESP32. A v1.0 é a última testada lá com 8 jogadores

## v1.0.0 (2026-11-10): lançamento

- **Aguenta 8 jogadores no ESP32:** três jeitos de o servidor travar ou derrubar gente foram corrigidos
  - Quem ficava parado pescando era desconectado quando alguém abria a página (o "LRU purge" do servidor HTTP fechava o socket mais quieto). Agora são 13 sockets, sem purge, e as páginas fecham a conexão logo depois de responder
  - Um jogador com o Wi-Fi ruim travava o jogo de todos por até 5 s a cada envio. Agora o envio espera no máximo 1 s e, se falhar, só aquela conexão é fechada (o perfil é salvo)
  - Celular que sumiu do Wi-Fi sem avisar segurava o slot para sempre. O keep-alive do TCP descobre em uns 20 s
- **`/status`:** a saúde do servidor em JSON (versão, tempo ligado, jogadores, memória livre e a menor até agora, tick médio e mais lento, ticks atrasados, envios que falharam). No ESP32 ela também sai no monitor serial a cada minuto. O servidor do PC tem a mesma rota
- **Robôs para o teste de carga** (`server\host\bots.exe`): N jogadores falsos (`robo1`, `robo2`...) entram, navegam, atiram e vendem sozinhos. A cada minuto mostram quantos estão jogando, as quedas, o maior buraco entre dois estados e o `/status`; no fim dizem se o teste passou
- Servidor do PC no Linux/macOS: um jogador caindo não derruba mais o servidor junto (`SIGPIPE`)
- O protocolo (versão 9) e os perfis não mudaram

## v0.9.0 (2026-11-10): água, luz, clima e sons

- **Shader de água:** o mar balança (os `~` ondulam uns 2 px), a crista das ondas clareia e o sol brilha onde elas se somam. As ondas ficam presas ao mundo, não à tela
- **Dia e noite iguais para todos:** a hora vem do relógio do servidor (o `tick`), e não mais de cada aba. Um dia dura 10 minutos
- **Luz à noite:** um shader escurece o mar e abre a luz da lanterna do seu barco (tremendo como chama), das lanternas dos outros barcos e dos **faróis** no cais do porto e de cada vila, com o facho girando. De noite o mar não reflete o sol
- **Clima no mapa todo**, decidido pelo servidor e anunciado para todos: começa limpo e, de 3 a 6 minutos depois, vem chuva ou neblina por 2 a 4 minutos
  - **Chuva:** riscos caindo e céu mais escuro; a pesca rende 25% a mais (soma com a tempestade)
  - **Neblina:** só se vê a 16 células do barco. O servidor nem manda os barcos e bichos de longe, então não dá para trapacear
  - Chuva e neblina entram e saem aos poucos, e o painel mostra o clima e quanto falta para mudar
- **Sons gerados por código**, sem nenhum arquivo de áudio: tiro, acerto, pesca, moeda, dano, item, sino de alerta, barco afundando e trovão junto do relâmpago, com o mar ao fundo e a chuva quando chove. **N** liga e desliga o som (no navegador, ele começa no primeiro clique)
- O shader funciona igual na web (WebGL 1) e no desktop (OpenGL 3.3). Se a placa não aceitar, o jogo segue sem o efeito
- Protocolo versão 9: o clima no fim do `S_STATE` e o evento 42 (`EV_WEATHER`)
- Os perfis da v0.8 continuam valendo sem conversão, porque o `profile_t` não mudou

## v0.8.0 (2026-11-10): bosses e armas únicas

- **Bosses**, um por vez, numa agenda própria (pode coincidir com uma tempestade): o primeiro entre 10 e 20 minutos e depois um a cada 20 a 40 minutos, anunciados para todos. Ficam 5 minutos no mar; se ninguém afundar, voltam para o fundo
  - **Megalodon** (45%): só em água funda, persegue o barco mais perto e, a 12 células, dá uma investida rápida que morde 25 de vida
  - **Kraken** (35%): fica parado e, a cada 3 s, os tentáculos agarram os 3 barcos mais perto (até 12 células), tiram 12 de vida, puxam e prendem por 2 s. Canhão e mosquete batem de fora do alcance
  - **Cthulhu** (20%): lento, vai em qualquer água e solta um anel de 8 tiros a cada 5 s. A até 15 células dele o leme fica invertido
- **Vida compartilhada:** cresce com o número de jogadores online quando o boss aparece, e todo mundo vê a mesma barra no alto da tela
- **Prêmio:** $1500, $2500 ou $5000, divididos pelo dano de cada um. Quem mais bateu leva a **arma única** do boss (com a bolsa cheia, passa para o seguinte), e quem deu pelo menos 10% do dano ganha um baú
- **Armas únicas**, sempre lendárias, que não saem de baú e o mecânico não combina:
  - **Dente do Megalodon:** conserta o seu barco com 25% do dano que causa
  - **Tentáculo do Kraken:** prende o alvo (barco, bicho ou boss) parado por 2 s
  - **Cajado de R'lyeh:** atira 3 tiros em leque
- Tela: os três bosses desenhados em ASCII (vermelhos quando atacam), tentáculos até os barcos, área da loucura esverdeada, boss no minimapa e no painel, avisos "Preso!" e "Loucura!", e alcance, recarga e poder das armas no inventário
- Para testar sem esperar, compile o servidor com `BOSS_FIRST=100` (o primeiro boss vem em 10 a 20 s)
- Protocolo versão 8: o boss no `S_STATE` (para todos, perto ou longe), flags "preso" e "louco", eventos 38 a 41 e os ids `0xA1` a `0xA3` de quem atacou
- Os perfis da v0.7 continuam valendo sem conversão, porque o `profile_t` não mudou

## v0.7.0 (2026-11-09): ecossistema, vilas, tubarões e eventos do mundo

- **Estoque de peixe por região:** o mar é dividido em regiões de 32x32 células. Pescar esvazia a região, a pesca rende menos quando ela está vazia e o peixe volta sozinho com o tempo (de vazia a cheia em uns 6 minutos). Cardumes aparecem mais onde tem peixe e vão embora quando a região cai abaixo de 20%
- **Vilas de pescadores** (`V`) em 3 ilhas, a 60–200 células do porto, sempre no mesmo lugar para o mesmo mapa. Cada vila compra peixe e conserta o barco (tecla E), paga 25% a mais pela espécie preferida dela e tem zona segura em volta
- **Tubarões** (`^`): até 10 no mar fundo, fora das zonas seguras. Caçam barcos fracos (vida abaixo de 120) e mordem 8 de vida a cada 1,5 s. Dá para afundar um com tiros e ganhar $15
- **Eventos do mundo**, um de cada vez, o primeiro entre 2 e 4 minutos e depois a cada 4 a 8 minutos, anunciados para todos:
  - **Tempestade:** anda com o vento, empurra o barco e tira vida aos poucos (só avaria, não afunda), mas a pesca rende em dobro
  - **Maré de lulas:** 6 cardumes de lula num ponto do mar fundo por 90 s
  - **Navio fantasma:** 300 de vida, persegue e atira em quem chegar perto. Ao afundar, divide $300 entre quem acertou, conforme o dano, e cada um ganha um item
- Tela: vilas no mapa e no minimapa, janela do lojista da vila, barra "Peixe na região" no painel, tubarões e navio fantasma com barra de vida, tempestade com chuva e relâmpagos, linha do evento no painel com tempo e direção, e o círculo do evento no minimapa
- Protocolo versão 7: estoque da região, bichos por perto e evento do mundo no `S_STATE`, flag "na vila", vilas no `S_MARKS`, eventos 33 a 37
- Os perfis da v0.6 continuam valendo sem conversão, porque o `profile_t` não mudou

## v0.6.0 (2026-11-09): sereia, mercenário e mecânico

- **Mercenário** no cais (NPC `M`, tecla B): fica com as bags dos outros e passa os peixes delas para o seu porão, até encher. Paga $25 por coroa, menos pela coroa que a sereia pediu
- **Sereia** numa pedra em mar aberto (`S`, a 70–110 células do porto, sempre no mesmo lugar para o mesmo mapa; zona segura em volta). Tecla E perto dela: roleta uma vez por minuto que pode roubar 10% do dinheiro (no máximo $100), dar a missão "derrote o jogador X" ou só cantar. O alvo fica sabendo que está sendo caçado
- Levar a coroa do alvo para a sereia **encanta** um item aleatório da bolsa: até +3, cada nível dá +25% (no mínimo +1) nos stats do item
- **Mecânico** no porto (NPC `C`, tecla C): junta dois itens do mesmo tipo num só, sorteado de novo pelo gerador. Sai no mínimo com a raridade do melhor; com raridades iguais, uma acima. O encanto maior fica. $80 a $600
- Tela: janelas do mercenário, da sereia e do mecânico, a sereia no mar e no minimapa, missão no painel e `+N` nos itens encantados
- Protocolo versão 6: `C_MERC`, `C_MERMAID`, `C_COMBINE`, eventos 20 a 32, flag "perto da sereia" no `S_STATE`, encanto e missão no `S_INVENTORY`, sereia no `S_MARKS`
- Perfis da v0.5 são convertidos sem perder nada (encantos e missão no fim do `profile_t`)

## v0.5.0 (2026-11-09): armas, PvP, morte e drops

- Tiro com a arma equipada: mire com o mouse e clique (ou Espaço); segurando, atira de novo quando a recarga acaba. O servidor cria o tiro e decide quem acertou
- Arpão (alcance 8, recarga 0,6 s), mosquete (14, 1,2 s) e canhão leve (18, 2 s); o dano é o do item, então a raridade e o afixo Afiado contam (`server/components/game/weapon.c`)
- O tiro voa célula por célula e dá para desviar; some ao acertar, na terra ou no fim do alcance
- Zona segura a até 21 células do porto: ninguém atira e tiro não tira vida
- Vida 0 por tiro = morte (bater na costa continua sendo só avaria). Cai uma **bag** com os peixes do porão e uma **coroa**, e o capitão renasce no porto com o barco inteiro
- Passar por cima pega o saque: a sua bag devolve os peixes; a bag e a coroa dos outros ficam no barco (até 4) para a v0.6. Saque no mar some em 5 minutos
- Tela: tiros `*`, bags `$` e coroas `W` no mar e no minimapa, mira `+` vermelha no alcance, barrinha de vida nos outros barcos, arma e recarga no painel, saque e abates/mortes no inventário
- Protocolo versão 5: `C_FIRE`, recarga, zona segura, vida dos outros barcos e tiros no `S_STATE`, saque e placar no `S_INVENTORY`, bags e coroas no `S_MARKS`
- Perfis da v0.4 são convertidos sem perder nada (saque e abates/mortes no fim do `profile_t`)

## v0.4.0 (2026-11-08): upgrades do barco

- Estaleiro no cais (NPC `E`, tecla U): vela, casco e leme com 5 níveis cada, de $150 a $2500
- Vela aumenta a velocidade; casco aumenta a vida e o porão (150 a 420 peixes); leme vira mais rápido
- Leme com inércia: o barco acelera, vira 45° por vez e desliza um pouco depois que você solta a tecla
- Vida do barco: bater na costa rápido (4 células/s ou mais) gasta; o cais não estraga. Com vida 0 o barco fica avariado e anda devagar até o reparo ($0,20 por ponto)
- Barra de vida e velocidade no painel
- O barco muda de desenho conforme o nível do casco e da vela, para você e para os outros
- Protocolo versão 4: `C_UPGRADE`, `C_REPAIR`, `S_BOAT`, vida e velocidade atual no `S_STATE`
- Perfis da v0.3 são convertidos em vez de apagados (campos novos sempre no fim do `profile_t`)

## v0.3.0 (2026-10-26): contas, inventário e itens procedurais

- Senha no perfil: o servidor guarda só sal + hash PBKDF2-SHA256 (mbedTLS/PSA no ESP32, C puro no PC, conferidos com o RFC 7914)
- Tela de entrada com campo de senha; nome novo cria a conta
- Itens procedurais: 10 itens-base, raridade (comum 70%, raro 22%, épico 7%, lendário 1%) e até 3 afixos; o item é salvo só como semente + tipo
- Bolsa com 12 itens e slots no barco: 1 arma, 1 ferramenta de pesca, 3 boosts
- Stats somados no barco: velocidade, vida, dano, produção (chance de pescar) e sorte (chance de baú)
- Baú com item aleatório ao pescar; capitão novo começa com uma vara de bambu
- Tela de inventário (tecla I): equipar, desequipar e jogar fora
- Protocolo versão 3: `C_JOIN` com senha, `C_EQUIP`, `C_DISCARD`, `S_INVENTORY`
- `perfis.bin` agora tem cabeçalho; arquivo de versão antiga é descartado

## v0.2.0 (2026-10-23): nova base em Odin + ESP32-S3

Reescrita seguindo a especificação SCOM 3. O protótipo TypeScript foi para o branch `prototipo-ts`.

- Cliente em Odin + raylib compilado para WebAssembly, desenhado em camadas ASCII (oceano, ilhas, vida marinha, barcos, efeitos, céu) sem texturas externas
- Céu com nuvens e ciclo de dia e noite; à noite só o entorno do barco fica claro
- Servidor autoritativo em C para ESP32-S3 (ESP-IDF 6.1): Wi-Fi, HTTP e WebSocket, serve o cliente da flash, mapa na PSRAM
- Servidor de teste para o PC usando o mesmo núcleo em C
- Protocolo binário compacto (docs/protocol.md)
- Mapa 512 x 512 gerado só com inteiros: cliente e servidor geram o mesmo oceano e conferem pelo checksum
- Pesca passiva por bioma, cardumes que migram, lojista no cais com preço que varia com a oferta
- Ranking com jogadores offline e perfis salvos (NVS no ESP32, arquivo no PC)
- Minimapa com cardumes e cardume mais próximo, mapa grande (M)

## v0.1.0 (2026-10-23): protótipo TypeScript

- Oceano, barcos online, pesca, cardumes, venda e ranking em Node + WebSocket (branch `prototipo-ts`)
