# Protocolo de rede

Cliente (navegador, WASM) e servidor (ESP32-S3 ou o servidor de teste do PC) conversam por **WebSocket em `/ws`**, sempre com **frames binários**. Cada frame carrega **uma mensagem**. O primeiro byte é o tipo; os números são **little-endian**.

O servidor é a autoridade: o cliente só manda intenções (para onde quer ir, o que quer vender). Posição, pesca, dinheiro e ranking são decididos no servidor.

Código: `server/components/game/include/protocol.h` (servidor) e `client/src/protocol.odin` (cliente). Mudou um, mude o outro e aumente `PROTOCOL_VERSION`.

## Tipos usados

| Tipo | Bytes | Observação |
| --- | --- | --- |
| `u8` / `i8` | 1 | |
| `u16` / `i16` | 2 | |
| `u32` | 4 | |
| `nome` | 1 + n | `u8` com o tamanho e depois os bytes (até 16, ASCII) |
| `senha` | 1 + n | igual ao `nome`, de 4 a 32 caracteres ASCII visíveis |
| dinheiro | `u32` | sempre em **centavos** |

## Cliente → servidor

| Byte | Mensagem | Conteúdo |
| --- | --- | --- |
| `0x01` | `C_JOIN` | `u8` versão do protocolo, `nome`, `senha`. Nome novo cria o perfil com essa senha |
| `0x02` | `C_INPUT` | `i8` dx, `i8` dy (−1, 0 ou 1). Mandado só quando a direção muda. A proa vira para essa direção e o barco acelera; (0, 0) solta o acelerador. Ver "Movimento contínuo" |
| `0x03` | `C_SELL` | `u8` espécie (`0xFF` = vender tudo). Só no cais do porto ou de uma vila |
| `0x04` | `C_EQUIP` | `u8` índice na bolsa (0 a 11). Equipa no slot do tipo do item; se já estiver equipado, desequipa |
| `0x05` | `C_DISCARD` | `u8` índice na bolsa. Joga o item fora (desequipa antes) |
| `0x06` | `C_UPGRADE` | `u8` peça (0 vela, 1 casco, 2 leme). Compra o próximo nível no estaleiro. Só no cais |
| `0x07` | `C_REPAIR` | Conserta o barco inteiro. Só no cais do porto ou de uma vila |
| `0x08` | `C_FIRE` | `u16` x, `u16` y: célula do mundo para onde atirar. Precisa de arma equipada, recarga zerada e estar fora da zona segura |
| `0x09` | `C_MERC` | Entrega o saque ao mercenário: os peixes das bags vão para o porão e as coroas viram recompensa. Só no cais |
| `0x0A` | `C_MERMAID` | `u8` ação: 0 fala (gira a roleta ou entrega a coroa da missão), 1 desiste da missão. Só perto da sereia |
| `0x0B` | `C_COMBINE` | `u8` índice a, `u8` índice b na bolsa: o mecânico junta os dois itens (mesmo tipo) num só, no lugar de `a`. Só no cais |
| `0x0C` | `C_BUY` | `u8` loja (0 armeiro, 1 + v mascate da vila v), `u8` oferta. No armeiro, só no cais do forte; no mascate, só no cais daquela vila |
| `0x0D` | `C_DELIVER` | Entrega a encomenda do mascate da vila onde o barco está |
| `0x0E` | `C_WAYPOINT` | `u8` índice (0 a 7), `u16` x, `u16` y: marca o waypoint; x = y = 0 apaga |
| `0x0F` | `C_FAVOR_POST` | `u8` tipo (1 entrega, 2 escolta, 3 socorro), `u8` espécie (entrega) ou minutos (escolta, 1 a 15), `u8` quantidade (entrega, 1 a 50), `u32` recompensa em centavos (mínimo $1). Entrega e escolta só no cais; socorro só avariado no mar. Ver "Quadro de favores" |
| `0x10` | `C_FAVOR_TAKE` | `u8` índice no quadro: aceita o favor |
| `0x11` | `C_FAVOR_CANCEL` | `u8` índice no quadro: quem pediu cancela; quem aceitou desiste |
| `0x12` | `C_STEER` | desde a v16: `i8` acelerador, `i8` leme (−127 a 127). Dirige como num barco de verdade, em vez das setas; vale até o próximo `C_INPUT`. Feito para robôs e RL. Ver "Movimento contínuo" |

## Servidor → cliente

| Byte | Mensagem | Quando | Conteúdo |
| --- | --- | --- | --- |
| `0x81` | `S_WELCOME` | ao entrar | `u8` seu id, `u32` semente do mapa, `u32` largura, `u32` altura, `u8` ticks por segundo, `u8` n, n × (`u16` rx, `u16` ry, `u32` checksum) das regiões de teste |
| `0x82` | `S_ERROR` | entrada recusada | `u8` código: 1 nome inválido, 2 nome já online, 3 servidor lotado, 4 versão diferente, 5 senha inválida (tamanho ou caractere), 6 senha errada |
| `0x83` | `S_STATE` | todo tick (10/s) | ver abaixo |
| `0x84` | `S_PLAYER` | quando alguém entra, a cada viagem nova de um NPC e a cada caçada nova de um pirata | `u8` id, `u8` cor, `u8` tipo (0 gente, 1 pescador NPC; desde a v18, 2 pirata), `u8` estratégia (do NPC: a da viagem, ver "Pescadores NPC"; do pirata: como escolheu a presa, ver "Piratas"), `nome` |
| `0x85` | `S_EVENT` | pesca, venda... | `u8` tipo, `u8` espécie, `u16` quantidade, `u32` valor |
| `0x86` | `S_RANK` | a cada 5 s e após vendas | `u8` n, n × (`u32` dinheiro, `u8` online, `nome`) |
| `0x87` | `S_MARKS` | a cada 1 s e quando um saque cai ou some | `u8` n, n × (`u16` x, `u16` y, `u8` tipo, `u8` extra) — pontos do minimapa |
| `0x88` | `S_PRICES` | a cada 1 s, após vendas e quando o balcão mais perto muda | `u8` balcão (0 = porto, 1 + v = vila v), `u16` preço em centavos de cada espécie (9). Cada jogador recebe os preços do balcão mais perto dele (ver "Mercado" abaixo) |
| `0x89` | `S_INVENTORY` | ao entrar e quando a bolsa muda | ver abaixo |
| `0x8A` | `S_BOAT` | ao entrar e depois de um upgrade | `u8` nível da vela, `u8` do casco, `u8` do leme (0 a 4) |
| `0x8B` | `S_CATALOG` | a cada 1 s para quem está no cais de uma vila, e logo depois de uma compra, entrega ou troca | ver abaixo |
| `0x8C` | `S_WAYPOINTS` | ao entrar e depois de cada `C_WAYPOINT` | `u8` n (8), n × (`u16` x, `u16` y): os waypoints do jogador, (0, 0) = vazio. Ficam no perfil e só o dono recebe |
| `0x8D` | `S_FAVORS` | a cada 2 s e quando o quadro muda | o quadro de favores, ver "Quadro de favores" |

### `S_STATE`

```
u32 tick
u16 x, u16 y            sua posição (a célula)
u8  fx, u8 fy           desde a v16: onde dentro da célula, em 1/256 (128 = no meio)
u16 proa                desde a v16: ângulo, 0 = leste, 16384 = sul, 32768 = oeste, 49152 = norte
u16 velocidade fina     desde a v16: em 1/16 de célula/s
u32 dinheiro
u16 capacidade do porão
u8  velocidade máxima (células/s)
u8  velocidade agora    sobe até a máxima e cai devagar (inércia)
u8  flags               bit 0 = está no cais, bit 1 = barco avariado (vida 0),
                        bit 2 = zona segura, bit 3 = perto da sereia,
                        bit 4 = no cais de uma vila, bit 5 = preso por um tentáculo,
                        bit 6 = louco (leme invertido perto do Cthulhu),
                        bit 7 = no cais do forte do armeiro
u16 vida, u16 vida máxima
u8  recarga             ticks até poder atirar de novo (0 = pronto)
u16 porão[9]            quantidade de cada espécie
u8  jogadores online     só pessoas (os pescadores NPC não contam)
u8  n, n × (u8 id, u16 x, u16 y, u8 fx, u8 fy, u8 proa, u8 visual, u8 vida%)
                        outros barcos a até 50 células; fx e fy como os seus (desde a v16),
                        proa = ângulo / 256 (0 leste, 64 sul, 128 oeste, 192 norte);
                        visual = nível do casco × 16 + nível da vela
u8  n, n × (u16 x, u16 y, u8 raio, u8 espécie)   cardumes a até 50 células
u8  n, n × (u16 x, u16 y)                        tiros voando a até 50 células
u8  estoque%            peixe que sobrou na região onde o barco está (0 a 100)
u8  n, n × (u8 tipo, u16 x, u16 y, u8 vida%)     bichos a até 50 células, no máximo 40 (0 tubarão, 1 navio fantasma; desde a v15: 2 boto, 3 água-viva; desde a v17: 4 barracuda, 5 jacaré, 6 orca)
evento do mundo (sempre vem, 10 bytes):
    u8  tipo            0 nenhum, 1 tempestade, 2 maré de lulas, 3 navio fantasma
    u16 x, u16 y        centro (no navio fantasma, onde ele está)
    u8  raio
    u16 segundos que faltam
    i8  vento dx, i8 vento dy   para onde a tempestade anda (−1, 0 ou 1)
boss (sempre vem, 20 bytes, para todos os jogadores, perto ou longe):
    u8  tipo            0 nenhum, 1 Megalodon, 2 Kraken, 3 Cthulhu
    u16 x, u16 y        centro do corpo
    u8  raio            o tiro acerta a até essa distância do centro
    u16 vida, u16 vida máxima   a vida é uma só para todos
    u16 segundos que faltam     para ele ir embora
    u8  batendo         1 enquanto um golpe está batendo (o desenho fica vermelho)
    u8  golpe           desde a v14: 0 nenhum, 1 investida, 2 mergulho, 3 frenesi (Megalodon),
                        4 tentáculos, 5 dash, 6 tinta, 7 redemoinho (Kraken), 8 anel, 9 chamado, 10 olhar (Cthulhu)
    u8  etapa           0 nenhuma, 1 chegando perto, 2 avisando, 3 batendo, 4 descansando
    u8  fase            1, ou 2 abaixo de metade da vida
    u16 x, u16 y        onde o golpe vai bater (o cliente desenha o aviso na etapa 2)
clima (sempre vem, 3 bytes, igual para todos):
    u8  clima           0 limpo, 1 chuva, 2 neblina
    u16 segundos até o clima mudar
```

Na neblina, a lista de outros barcos e a de bichos só trazem quem está a até 16 células (distância em linha reta). Tiros e o boss continuam vindo.

### Eventos (`S_EVENT`)

| Tipo | Significado |
| --- | --- |
| 1 | pescou `quantidade` da `espécie` |
| 2 | vendeu `quantidade` peixes por `valor` centavos |
| 3 | porão cheio |
| 4 | nada daquela espécie para vender |
| 5 | boas-vindas |
| 6 | achou um baú: `espécie` = tipo do item, `quantidade` = raridade |
| 7 | achou um baú, mas a bolsa está cheia |
| 8 | bateu na costa: `quantidade` = dano, `valor` = vida que sobrou |
| 9 | barco avariado (vida 0): anda a 2 células/s até o reparo |
| 10 | comprou upgrade: `espécie` = peça, `quantidade` = nível novo, `valor` = preço |
| 11 | consertou: `quantidade` = vida recuperada, `valor` = preço |
| 12 | dinheiro não dá: `valor` = preço |
| 13 | seu tiro acertou: `espécie` = id do alvo, `quantidade` = dano, `valor` = vida que sobrou nele |
| 14 | você tomou um tiro ou um ataque: `espécie` = id de quem atirou (`0x81` navio fantasma, `0xA0` + tipo do boss), `quantidade` = dano, `valor` = vida que sobrou |
| 15 | não dá para atirar na zona segura |
| 16 | você afundou alguém: `espécie` = id do alvo |
| 17 | você afundou: `espécie` = id de quem atirou (`0xFF` se já saiu; `0x80` tubarão, `0x81` navio fantasma, `0x83` água-viva, `0x85` jacaré, `0x86` orca, `0xA1` Megalodon, `0xA2` Kraken, `0xA3` Cthulhu), `quantidade` = peixes que ficaram na bag |
| 18 | pegou um saque: `espécie` = tipo (1 bag, 2 coroa), `quantidade` = 1 se era seu |
| 19 | achou um saque, mas o barco já carrega 4 |
| 20 | mercenário: `quantidade` = peixes que foram para o porão, `valor` = recompensa pelas coroas, `espécie` = 1 se sobrou peixe na bag (porão cheio) |
| 21 | mercenário: nada para entregar (`espécie` = 1 se é porque o porão está cheio) |
| 22 | a roleta ainda não girou de novo: `valor` = segundos que faltam |
| 23 | roleta: a sereia roubou `valor` centavos |
| 24 | roleta: missão nova (o nome do alvo vem no `S_INVENTORY`) |
| 25 | a sereia mandou alguém atrás de você: `espécie` = id do caçador |
| 26 | roleta: ela só cantou |
| 27 | missão: você ainda não tem a coroa do alvo |
| 28 | encanto: `espécie` = tipo do item, `quantidade` = nível novo, `valor` = índice na bolsa |
| 29 | missão: nenhum item na bolsa pode ser encantado (bolsa vazia ou tudo no nível 3) |
| 30 | desistiu da missão |
| 31 | mecânico: `espécie` = tipo do item novo, `quantidade` = raridade, `valor` = preço |
| 32 | mecânico: os dois itens precisam ser do mesmo tipo |
| 33 | um bicho te mordeu (ou queimou, a água-viva; ou deu o bote, o jacaré): `espécie` = tipo do bicho, `quantidade` = dano, `valor` = vida que sobrou |
| 34 | seu tiro acertou um bicho: `espécie` = tipo, `quantidade` = dano, `valor` = vida que sobrou nele |
| 35 | você afundou um bicho: `espécie` = tipo, `valor` = recompensa; no navio fantasma, `quantidade` = seu dano e `valor` = sua parte; no boto, `valor` = a multa paga e `quantidade` = a reputação perdida |
| 36 | começou um evento do mundo: `espécie` = tipo, `quantidade` = segundos, `valor` = x + y × 65536 |
| 37 | o evento do mundo acabou: `espécie` = tipo |
| 38 | apareceu um boss: `espécie` = tipo, `quantidade` = segundos, `valor` = x + y × 65536 |
| 39 | seu tiro acertou o boss: `espécie` = tipo, `quantidade` = dano, `valor` = vida que sobrou nele |
| 40 | o boss foi embora: `espécie` = tipo, `quantidade` = 1 se afundou (0 se o tempo acabou), `valor` = id de quem levou a arma única + 1 (0 = ninguém) |
| 41 | sua parte do prêmio do boss: `espécie` = tipo, `quantidade` = seu dano, `valor` = centavos |
| 42 | o clima mudou (vai para todos): `espécie` = clima novo (0 limpo, 1 chuva, 2 neblina), `quantidade` = segundos que ele dura |
| 43 | comprou no armeiro ou no mascate: `espécie` = tipo do item, `quantidade` = raridade, `valor` = preço |
| 44 | mascate: esse item já foi vendido (volta na próxima troca) |
| 45 | os mascates trocaram o catálogo (vai para todos): `quantidade` = minutos até a próxima troca |
| 46 | entregou a encomenda: `espécie` = espécie, `quantidade` = peixes, `valor` = pagamento (o baú vem num evento 6 ou 7 em seguida) |
| 47 | encomenda: você já entregou neste catálogo |
| 48 | encomenda: falta peixe: `espécie` = espécie, `quantidade` = quantos ele pede, `valor` = quantos você tem |
| 49 | favor: seu pedido entrou no quadro. `espécie` = tipo do favor, `valor` = recompensa (já em garantia) |
| 50 | favor: aceito (`quantidade` 0: alguém aceitou o seu; 1: você aceitou) |
| 51 | favor: cumprido (`quantidade` 0: o seu; 1: você cumpriu e recebeu `valor`) |
| 52 | favor: venceu o prazo (a garantia voltou; quem tinha aceitado perdeu 1 de reputação) |
| 53 | favor: recusado. `espécie` = por quê: 1 já tem um pedido aberto, 2 recompensa fora do seu dinheiro (ou menos de $1), 3 lugar errado, 4 quadro cheio, 5 pedido inválido, 6 não dá para aceitar |
| 54 | favor: cancelado (`quantidade` 1 = o ajudante desistiu, ou foi você que desistiu) |
| 55 | favor: a escolta falhou, quem pediu afundou (a garantia voltou) |
| 56 | desde a v17: um bicho roubou peixe do seu porão: `espécie` = peixe, `quantidade` = 1, `valor` = tipo do bicho (4, barracuda) |
| 57 | desde a v18: você afundou um pirata: `espécie` = id dele, `valor` = recompensa ($80). Chega logo antes do `EV_KILL` |

### `S_INVENTORY`

```
u8  n                   tamanho da bolsa (12)
n × item (17 bytes):
    u8  tipo            0 = slot vazio
    u8  raridade        0 comum, 1 raro, 2 épico, 3 lendário
    u8  equipado        0 = não; 1 arma, 2 ferramenta, 3 a 5 boosts
    u8  encanto         0 a 3 (já somado nos stats)
    u8  afixos[3]       0xFF = sem afixo
    i16 stats[5]        velocidade, vida, dano, produção, sorte
i16 stats[5]            total do barco (base + equipados)
u16 abates, u16 mortes
u8  n                   saques que o barco carrega (4)
n × (u8 tipo, u16 peixes, nome do dono)          tipo 0 = vazio, 1 bag, 2 coroa
u8  missão              1 = a sereia pediu uma coroa
nome do alvo            vazio sem missão
```

### `S_CATALOG`

```
u8  vila                índice da vila (a mesma ordem das marcas MARK_VILLAGE)
u16 segundos até a troca do catálogo
u8  n                   itens à venda (2)
n × (item (17 bytes, como no S_INVENTORY; tipo 0 = já vendido), u32 preço)
u8  espécie da encomenda
u8  quantos peixes ele pede
u8  já entregou         1 = você já entregou neste catálogo
```

O item é guardado no servidor só como `u32 semente + u8 tipo`; raridade, afixos e números saem da semente (`server/components/game/items.c`). O servidor manda o item já pronto, então o cliente não roda o gerador.

### Itens

| Id | Item | Slot | Stat principal (comum) |
| --- | --- | --- | --- |
| 1 | Arpão | arma | dano 5–8 |
| 2 | Mosquete | arma | dano 8–12 |
| 3 | Canhão leve | arma | dano 12–18 |
| 4 | Vara de bambu | ferramenta | produção 5–10 |
| 5 | Rede de pesca | ferramenta | produção 12–20 |
| 6 | Rede de arrasto | ferramenta | produção 20–30 |
| 7 | Motor a vapor | boost | velocidade 1–2 |
| 8 | Casco reforçado | boost | vida 15–30 |
| 9 | Amuleto de búzios | boost | sorte 5–12 |
| 10 | Isca encantada | boost | produção 4–8 |
| 11 | Dente do Megalodon | arma única | dano 9–11 |
| 12 | Tentáculo do Kraken | arma única | dano 7–9 |
| 13 | Cajado de R'lyeh | arma única | dano 6–8 |

| Id | Afixo | Stat (comum) |
| --- | --- | --- |
| 0 | Veloz | velocidade 1 |
| 1 | Robusto | vida 5–15 |
| 2 | Afiado | dano 2–5 |
| 3 | do Pescador | produção 4–10 |
| 4 | da Sorte | sorte 3–8 |

As armas únicas só caem dos bosses, são sempre lendárias (×2,2, 3 afixos), não saem de baú e o mecânico não as combina.

Raridade: comum 70% (×1,0, 0 ou 1 afixo), raro 22% (×1,3, 1 afixo), épico 7% (×1,65, 2 afixos), lendário 1% (×2,2, 3 afixos). Produção é % a mais na chance de pescar; sorte é a chance de baú, em milésimos, somada aos 4‰ de base a cada peixe.

### Barco e estaleiro

Movimento com inércia: o `C_INPUT` diz para onde o jogador quer ir; a proa gira 45° por vez até apontar para lá, o barco acelera 1 célula/s por tick até a velocidade máxima e, sem tecla, perde 1 célula/s a cada 2 ticks. Parado, vira na hora.

Bater na costa a 4 células/s ou mais tira 2 de vida por célula/s (o cais não estraga). Com vida 0 o barco fica avariado. O reparo custa $0,20 por ponto de vida.

| Nível | Preço | Vela: velocidade | Casco: porão | Casco: vida | Leme: ticks por 45° |
| --- | --- | --- | --- | --- | --- |
| 0 | já vem | +0 | 150 | +0 | 5 |
| 1 | $150 | +1 | 200 | +25 | 4 |
| 2 | $400 | +2 | 260 | +55 | 3 |
| 3 | $1000 | +3 | 330 | +90 | 2 |
| 4 | $2500 | +5 | 420 | +140 | 1 |

A tabela está em `server/components/game/boat.c` e, para a tela do estaleiro, em `client/src/boat.odin`.

### Armas, PvP e morte

O cliente só diz para onde quer atirar (`C_FIRE`); o servidor cria o tiro, anda com ele uma célula por vez e decide quem acertou. O dano é o stat de dano do item (a raridade e o afixo Afiado contam).

| Arma | Alcance | Recarga | Velocidade do tiro |
| --- | --- | --- | --- |
| Arpão | 8 células | 0,6 s | 2 células/tick |
| Mosquete | 14 células | 1,2 s | 3 células/tick |
| Canhão leve | 18 células | 2,0 s | 2 células/tick |
| Dente do Megalodon | 10 células | 0,8 s | 3 células/tick |
| Tentáculo do Kraken | 12 células | 1,0 s | 3 células/tick |
| Cajado de R'lyeh | 16 células | 1,5 s | 2 células/tick |

Poderes das armas únicas: o **Dente** conserta o seu barco com 25% do dano que causa (no mínimo 1); o **Tentáculo** prende o alvo (barco, bicho ou boss) parado por 2 s; o **Cajado** atira 3 tiros em leque (o do meio e um a uns 14° de cada lado).

A tabela está em `server/components/game/weapon.c` e, para a mira, em `client/src/weapon.odin`.

- O tiro acerta um barco na mesma linha, a até 1 célula para o lado. Some ao acertar, ao bater na terra ou no fim do alcance.
- **Zona segura**: a até 21 células do centro do porto ninguém atira e tiro não tira vida.
- **Vida 0 por tiro = morte** (bater na costa continua sendo só avaria; um barco avariado afunda com qualquer tiro). Quem morre deixa no mar uma **bag** com os peixes do porão e uma **coroa**, perde o saque que carregava e renasce perto do porto com o barco inteiro.
- Passar por cima de uma bag ou coroa pega o saque. A sua volta para você (os peixes voltam ao porão); a dos outros fica no barco, até 4. Saque no mar some em 5 minutos.

### NPCs: mercenário, sereia e mecânico

- **Mercenário** (no cais): fica com as bags dos outros e passa os peixes delas para o seu porão, até encher (o resto fica na bag). Paga $25 por coroa, menos pela coroa do alvo da sua missão.
- **Sereia** (numa pedra em mar aberto, 70 a 110 células do porto, sempre no mesmo lugar para a mesma semente; zona segura de 8 células em volta). Sem missão, a roleta gira uma vez por minuto: 40% ela rouba 10% do seu dinheiro (no máximo $100), 45% dá a missão "derrote o jogador X" (alguém online, se tiver), 15% só canta. Com a missão, entregar a coroa do alvo encanta um item aleatório da bolsa.
- **Encanto**: até o nível 3, cada nível soma 25% (no mínimo +1) em cada stat positivo do item. Fica no perfil, ao lado do item, e some se o item for jogado fora.
- **Mecânico** (no cais): junta dois itens do mesmo tipo num só, sorteado de novo pelo gerador. Sai no mínimo com a raridade do melhor dos dois; com raridades iguais, uma acima. O encanto maior fica. Nunca sai comum (dois comuns dão um raro). Preço pela raridade que sai: $80 (raro), $250 (épico), $600 (lendário).

### Pescadores NPC

- São barcos de verdade, com os mesmos ids dos jogadores: 0 a 7 são de gente, 8 a 71 são dos NPCs (`MAX_PLAYERS` 72). Chegam ao cliente pelo `S_PLAYER` com o tipo 1 e aparecem nos "outros barcos" do `S_STATE`, como qualquer um. O cliente desenha o NPC de outra cor, com `~` antes do nome, e mostra a estratégia quando ele está a até 12 células.
- Cada NPC mora numa "casa": o porto ou uma vila. O servidor de teste põe 6 no porto e 6 em cada vila que está a até 300 células de alguém (`cananeia-host pasta porta npcs_porto npcs_vila` muda). Os de vila nascem no cais dela, um por segundo, e vão embora quando ninguém está a até 500 células da vila nem do barco; o id fica livre e pode voltar com outro NPC, que chega com um `S_PLAYER` novo. O ESP32 não põe nenhum.
- Pescam, vendem, consertam, batem na costa, tomam mordida e morrem como todo mundo. Não atiram, não recolhem bag nem coroa, não entram no ranking e não fazem nascer cardume nem tubarão em volta deles. Afundado, um NPC deixa a bag com o porão (sem coroa).
- Cada um escolhe a estratégia da viagem com um bandido multibraço (`brain.c`): perto do porto, caçar cardume, região de estoque cheio ou ir vender na vila que paga mais. A recompensa é o lucro da viagem por minuto. Perto de casa, estoque cheio e vila sorteiam a área de pesca em volta da casa. A estratégia vai no `S_PLAYER` (0 perto de casa, 1 caçar cardume, 2 estoque cheio, 3 vender na vila), reenviado para todos no começo de cada viagem.

### Piratas

- Desde a v18. São barcos de verdade, como os pescadores NPC: usam os ids 8 a 71, chegam pelo `S_PLAYER` com o tipo 2 e aparecem nos "outros barcos" do `S_STATE`. O cliente desenha o pirata em vermelho, com "Pirata" antes do nome, e mostra como ele escolheu a presa quando está a até 12 células.
- Nascem para quem está a 120 células ou mais do porto e sem outro pirata a até 200 células: o primeiro depois de 5 min de servidor, e depois no máximo um a cada 2 min, até 4 no mar. Nascem a 60 a 100 células desse barco, em água funda ou normal, com um canhão comum, o barco um nível acima do de fábrica (vela, casco e leme 1: 6 células/s e 125 de vida) e 5 a 20 peixes de saque no porão. Os NPCs de vila deixam os últimos 4 ids livres para eles. Vão embora quando não tem gente a até 500 células.
- Não pescam nem vendem. Rondando, procuram presa a até 40 células: qualquer barco fora da zona segura, de gente ou pescador NPC (o NPC caçado volta para casa). Chegam a umas 8 células, rodeiam a presa e atiram com o canhão. Se afundam a presa, vão até a bag dela e levam os peixes que couberem no porão (30 s para isso). Desistem quando a presa entra na zona segura, foge para mais de 80 células ou depois de 2 min.
- Com menos de 30% da vida, fogem do barco mais perto e somem quando não tem gente a até 120 células. Afundado, o pirata larga a bag com o porão (o saque e o que pegou), quem afundou ganha $80 (`EV_PIRATE_SUNK`) e ele sai do mar.
- Um bandido multibraço (`brain.c`), um só para todos os piratas, escolhe como escolher a presa no começo de cada caçada: a mais rica (dinheiro mais o porão pelo preço do porto), a mais fraca (menos vida) ou a mais sozinha (mais longe de outro barco). A recompensa é o que entrou no porão (pelo preço do porto) menos o conserto da avaria que ele levou, e menos $200 se ele afundou. A escolha vai no `S_PLAYER` (0 rico, 1 fraco, 2 sozinho). `server/host/test_pirates` testa tudo isso.

### Quadro de favores (`S_FAVORS`)

Um capitão pede um favor e deixa a recompensa **em garantia**: o dinheiro sai na hora (`C_FAVOR_POST`) e fica guardado no perfil (`escrow`). Ela vai para quem cumprir, ou volta para quem pediu quando o prazo acaba ou quando ele cancela antes de alguém aceitar. Se o servidor reiniciar, os favores somem e a garantia volta.

| Tipo | Onde pede | Prazo | Cumprido quando |
| --- | --- | --- | --- |
| 1 entrega | no cais de um balcão | 20 min | o ajudante chega no mesmo balcão com os peixes: vão para o porão de quem pediu (se estiver jogando e couber); o resto é vendido ali e o dinheiro vai para ele |
| 2 escolta | no cais | minutos + 5 | o ajudante fica a até 30 células de quem pediu pelos minutos combinados, contando só com quem pediu fora do cais. Se quem pediu afundar, falha |
| 3 socorro | no mar, avariado | 10 min | o ajudante fica parado a até 2 células por 5 s: o barco volta com 50% da vida. Some sozinho se quem pediu consertar, afundar ou sair |

- Cada capitão tem no máximo 1 pedido aberto e 1 favor aceito; o quadro guarda até 16.
- Reputação (no perfil): +1 para quem cumpre; −1 para quem aceita e deixa o prazo acabar, para quem desiste e para quem cancela depois de alguém aceitar (aí a garantia vai para o ajudante).
- Pescadores NPC aceitam entregas que ficam 2 min sem ninguém, se já têm os peixes e estão a até 300 células do balcão. Eles recebem só o dinheiro (NPC não tem reputação). Se largarem a viagem, o favor volta para o quadro.

Mandado a cada 2 s e quando algo muda, para cada jogador:

```
i16 sua reputação
u8  n
n × {
  u8  índice (para C_FAVOR_TAKE / C_FAVOR_CANCEL)
  u8  tipo, u8 estado (1 aberto, 2 aceito)
  u8  espécie, u8 quantidade (entrega) ou minutos (escolta)
  u32 recompensa em centavos
  u16 segundos até o prazo
  u16 x, u16 y          entrega: o balcão; escolta: onde pediu; socorro: onde o barco avariado está agora
  u8  andamento em %    escolta e socorro
  i16 reputação de quem pediu
  nome quem pediu
  u8  quem aceitou: 0 ninguém, 1 gente, 2 pescador NPC
  nome quem aceitou (vazio se ninguém)
}
```

### Marcas do minimapa (`S_MARKS`)

Cada barco recebe só os cardumes a até 1024 células dele (no máximo 120). Bags e coroas vão sempre. Forte, vilas e pedras da sereia só vão quando estão na tela do barco (até 50 células): o resto do mapa se descobre navegando. Vilas ficam em 1 de cada 3 regiões de Mangue ou Arquipélago, e a sereia em 1 de cada 2 regiões de Recife; o porto o cliente desenha sempre.

| Tipo | Extra |
| --- | --- |
| 1 cardume | espécie |
| 2 bag | 0 |
| 3 coroa | 0 |
| 4 sereia | 0 |
| 5 vila de pescadores | espécie que ela paga 25% mais caro |
| 6 forte do armeiro | 0 |

Bosses e outros NPCs entram aqui como tipos novos.

### Mercado

- Cada balcão de venda tem o seu mercado: o do porto é o balcão 0 e a vila `v` é o balcão `1 + v`. Vender no porto não mexe direto no preço da vila, e vice-versa.
- **Procura**: cada balcão paga de 70% a 150% do preço base de cada espécie. Começa em 100%, menos 20% se a espécie sobra no bioma do balcão (a sardinha na Baía, o camarão no Mangue), mais 20% se ela é rara ali, e mais ou menos até 10% pela semente. A cada 10 min a procura se ajusta ao que o balcão recebeu nesses 10 min (v1.3): cada espécie é comparada pela fatia que ela teve nas vendas dali contra a fatia que teve no mar todo. Recebeu o dobro da sua parte ou mais, cai 5%; 25% a mais, cai 2%; metade ou menos, sobe 5%; 25% a menos, sobe 2%. Espécie que ninguém vendeu em lugar nenhum sobe 2% em todos os balcões. Com menos de 20 peixes vendidos ali, ou dentro da faixa, volta 1% para a inicial. Tem ainda ±1% de sorteio, e nunca se afasta mais de 30% da inicial. O servidor de teste pode voltar à deriva por sorteio da v1.2 (até 5% para um lado, no máximo 15% da inicial) com `game_adaptive_market(0)`.
- **Pressão**: vender 200 peixes de uma espécie num balcão derruba o preço dela ali pela metade (nunca abaixo de 30%). A pressão cai 1% por segundo.
- **Difusão**: a cada 5 s, cada par de balcões a menos de 512 células (a maior distância entre `|dx|` e `|dy|`) troca 1% da diferença de pressão, menos quanto mais longe. O que sai de um entra no outro, então despejar peixe numa vila derruba um pouco o preço das vilas vizinhas, mas não o do mar todo.
- O preço da vila para a espécie favorita dela leva mais 25% por cima de tudo isso.

### Comércio: armeiro e mascates

- **Forte do armeiro** (na costa de uma ilha, 40 a 90 células do porto, longe da sereia e das vilas, sempre no mesmo lugar para a mesma semente; zona segura de 8 células): vende as armas comuns com a raridade garantida (afixos e números sorteados). Ofertas: 0 Arpão comum $40, 1 Arpão raro $400, 2 Mosquete comum $120, 3 Mosquete raro $1.000, 4 Canhão leve comum $300, 5 Canhão leve raro $2.400. Só cobra se couber na bolsa.
- **Mascate** (no cais de cada vila): 2 itens épicos de qualquer tipo (menos as armas dos bosses), já com encanto +1 ou +2, a $40.000 mais $15.000 por nível de encanto. Uma unidade de cada: quem comprar primeiro leva, e o item fica vendido até a troca.
- **Encomenda** (também no mascate): N peixes de uma espécie que está a 80% ou mais do preço cheio no balcão da vila, uns $300 em peixe (de 5 a 50). Paga o dobro do preço do balcão da vila **na hora da entrega**, mais um baú, e a entrega pesa nesse balcão como uma venda. Cada perfil entrega uma vez por catálogo.
- O catálogo de todas as vilas troca junto a cada 30 min. Ele não é salvo: o servidor que reinicia sorteia um novo.

### Ecossistema e eventos do mundo

- **Estoque de peixe**: o mapa é dividido em regiões de 32 × 32 células, cada uma com até 250 peixes. Só as regiões que alguém pescou ficam guardadas (as outras estão cheias). Pescar tira do estoque, e a chance de pescar é multiplicada por `estoque / 250`. O estoque cresce sozinho a cada 5 s (devagar quando está vazio ou cheio, rápido no meio): uma região vazia volta em uns 6 minutos. Cardumes nascem mais onde tem peixe e vão embora quando a região cai abaixo de 20%.
- **Vilas** (3, entre 60 e 200 células do porto, na costa de outras ilhas, sempre no mesmo lugar para a mesma semente; zona segura de 10 células): o lojista e o reparo funcionam, e a vila paga 25% a mais pela espécie preferida. Estaleiro, mercenário e mecânico só no porto.
- **Tubarões** (10 no mar, um novo a cada 30 s se faltar): só nadam em água funda ou normal, fora das zonas seguras. Caçam o barco mais perto a até 15 células que tenha menos de 75% da vida (até a v1.3, menos de 120 de vida), a 7 células/s, e mordem 8 de vida a cada 1,5 s. Vida 0 por mordida é morte. 40 de vida; afundar um vale $15.
- **Botos-cinza** (desde a v15; por barco: 4 na Baía, 6 no Mangue, 3 no Arquipélago, nascem em grupos de 2 ou 3): nadam em qualquer água, até no porto, e não atacam ninguém. Seguem o barco mais perto a até 12 células, a 6 células/s, e ficam a umas 3 células dele. Com um boto a até 6 células, a pesca andando rende 50% a mais, e nenhum tubarão caça o barco. Atirar num boto faz os botos fugirem do atirador e o evitarem por 10 min. Matar um (30 de vida) custa $100 de multa (ou o que tiver) e 2 de reputação.
- **Águas-vivas** (desde a v15; manchas de 6 a 10 num raio de 4 células, em água funda a 80 células ou mais do porto; por barco: 1 mancha no Arquipélago e no Abismo, 2 no Mar aberto e no Recife): não caçam. A mancha boia 1 célula a cada 3 s para um lado (na tempestade, com o vento) e some depois de 4 a 5 min. Encostado numa (a até 1 célula), o barco anda no máximo 2 células/s e cada uma queima 3 de vida a cada 1 s; vida 0 por queimadura é morte. Não queimam na zona segura. 5 de vida, sem recompensa. Os pescadores NPC desviam delas.
- **Barracudas** (desde a v17; cardumes de 4 a 6, a 50 células ou mais do porto; por barco: 3 cardumes no Recife, 2 no Arquipélago, 1 no Mar aberto): nadam em qualquer água, fora das zonas seguras, e não tiram vida. Vão atrás do barco mais perto a até 18 células que tenha peixe no porão, a 9 células/s, e, coladas nele, cada uma rouba 1 peixe a cada 2 s (uma espécie sorteada pelo que tem no porão: a que tem mais sai mais). Depois de roubar 5, a barracuda está satisfeita e só passeia. Um cardume leva uns 28 peixes de um barco parado, e uns 6 de quem foge logo. 15 de vida; afundar uma vale $5.
- **Jacarés** (desde a v17; por barco: 4 no Mangue, nascem no raso): só nadam no raso e na água normal, fora das zonas seguras. Esperam parados; barco a até 3 células leva o bote: o jacaré corre a 12 células/s por até 2 s e morde 15 de vida uma vez. Depois descansa 8 s e volta a 2 células/s para o lugar onde esperava. Água funda é refúgio. 60 de vida; afundar um vale $25.
- **Orcas** (desde a v17; em água funda a 80 células ou mais do porto; por barco: 2 no Abismo, 1 no Mar aberto): só nadam em água funda ou normal. Caçam primeiro o tubarão mais perto a até 20 células (25 por mordida: 2 mordidas afundam um) e, sem tubarão, o barco ferido mais perto (com menos de 60% da vida), a 8 células/s, mordendo 12 a cada 2 s. Quem atira numa orca vira o alvo dela, com qualquer vida. Com menos de 40% da vida, ela foge do barco mais perto e não ataca mais. 120 de vida; afundar uma vale $60.
- **Eventos**: um por vez, o primeiro de 2 a 4 min depois de o servidor ligar e depois um a cada 4 a 8 min, sempre a 40 células ou mais do porto e nunca dentro de zona segura.
  - **Tempestade** (2 min, raio 25): anda 1 célula a cada 2 s com o vento; empurra o barco 1 célula por segundo e tira 1 de vida a cada 2 s (só avaria, não afunda); a pesca dentro dela vale o dobro.
  - **Maré de lulas** (1 min 30 s, raio 20, em água funda): 6 cardumes de lula-gigante e o estoque da região cheio.
  - **Navio fantasma** (2 min 30 s): vê qualquer barco a até 20 células, chega a 6 e atira 10 de dano a cada 2 s (alcance 12). 300 de vida; afundá-lo dá $300 divididos pelo dano de cada um e um baú para cada um que acertou. Se o tempo acabar, ele some.

### Bosses

- Um por vez, numa agenda separada dos eventos do mundo (pode ter tempestade e boss juntos): o primeiro de 10 a 20 min depois de o servidor ligar, depois um a cada 20 a 40 min. Sem ninguém online, espera. Nasce a 60 células ou mais do porto, nunca em zona segura, e vai embora depois de 5 min se ninguém afundar.
- Sorteio: Megalodon 45%, Kraken 35%, Cthulhu 20%.
- **Vida compartilhada**: base + um tanto por jogador online na hora em que aparece. O tiro acerta a até `raio` células do centro.
- **Prêmio**: o dinheiro é dividido pelo dano de cada um; a arma única vai para quem mais bateu (com a bolsa cheia, passa para o seguinte); quem deu pelo menos 10% do dano ganha um baú.

| Boss | Vida | Raio | Prêmio | Arma única | Como anda |
| --- | --- | --- | --- | --- | --- |
| Megalodon | 600 + 300 por jogador | 2 | $1500 | Dente | só em água funda, 5 células/s atrás do barco mais perto (até 25) |
| Kraken | 900 + 450 por jogador | 3 | $2500 | Tentáculo | só em água funda; parado (só o dash o tira do lugar) |
| Cthulhu | 1500 + 600 por jogador | 4 | $5000 | Cajado | qualquer água, 2 células/s; a até 15 células dele o leme fica invertido |

**Golpes (v1.3).** Cada golpe passa por quatro etapas: chegar perto (só a investida; no máximo 4 s), **avisar** (o cliente desenha onde vai bater: dá para sair), bater e descansar. Abaixo de metade da vida o boss entra na **fase 2**: descansa 30% menos e ganha o último golpe da lista. Nunca usa o mesmo golpe 3 vezes seguidas.

| Boss | Golpe | Aviso | O que faz | Descanso |
| --- | --- | --- | --- | --- |
| Megalodon | Investida | 0,5 s, linha até o barco | chega a 12 células, corre a 12 células/s até o ponto avisado e morde 25 quem estiver colado | 3 s |
| Megalodon | Mergulho | 2 s, círculo que segue o barco e trava no último 0,8 s | some (tiro passa por cima) e sai no círculo: 30 em quem estiver a até 2 células | 4 s |
| Megalodon | Frenesi (fase 2) | 0,5 s | 6 s nadando a 8 células/s, mordendo 12 a cada 1,5 s | 4 s |
| Kraken | Tentáculos | 0,8 s, borda de 12 células | agarra os 3 barcos mais perto (até 12): 12 de dano, puxa 2 células, prende 2 s | 2,5 s |
| Kraken | Dash | 0,8 s, linha de 10 células | dispara em linha reta (2 células por tick): 20 em cada barco no caminho | 3,5 s |
| Kraken | Tinta | 0,6 s | 12 jatos em volta, a cada 30°: 10 de dano, alcance 14 | 3 s |
| Kraken | Redemoinho (fase 2) | 0,6 s, borda de 18 células | 4 s puxando 1 célula por segundo quem está a até 18 células (3 de dano a cada puxão) | 5 s |
| Cthulhu | Anel | 0,5 s | 8 tiros (12 de dano, alcance 16); cada anel gira 22,5° em relação ao anterior | 4,5 s |
| Cthulhu | Chamado do abismo | 1 s | 2 tubarões perto do barco que ele persegue | 6 s |
| Cthulhu | Olhar (fase 2) | 1 s, linha de 20 células | 35 em quem estiver a até 1 célula da linha | 4,5 s |

**Bosses adaptativos.** Quem escolhe o golpe é um bandido ε-guloso (`brain.c`, o mesmo dos pescadores NPC), um por tipo de boss, que lembra de uma aparição para outra (até o servidor reiniciar). A nota de um golpe é 10 × o dano que ele deu (inclusive os tiros e os tubarões chamados) menos o dano que o boss levou do começo do golpe até o fim do descanso. `server/host/test_boss` mostra o que cada boss aprende contra robôs que lutam de longe e de perto.

### Movimento contínuo

Desde a v16 o barco não pula de célula em célula: a posição é guardada em 1/256 de célula e a proa é um ângulo (65536 = uma volta). As contas são todas com inteiros (uma tabela de seno de 65 valores), então a mesma semente dá exatamente o mesmo caminho.

- **Por tick** (10/s): o leme gira a proa, o acelerador muda a velocidade, e o barco anda `velocidade / 10` células na direção da proa, em passos de no máximo meia célula.
- **Leme**: com o leme todo, a proa gira 45° em 5, 4, 3, 2 ou 1 tick, conforme o nível do leme do barco. Parado, a proa vira na hora.
- **Acelerador**: todo para a frente sobe 1 célula/s a cada tick, até a velocidade máxima do barco. Solto, o barco perde 0,5 célula/s por tick; freando todo, 1 célula/s por tick (para na metade do tempo).
- **Pelas setas** (`C_INPUT`): o servidor vira a proa para a direção pedida (sempre pelo lado mais curto, no máximo o que o leme deixa por tick) e acelera; sem seta, solta o acelerador. Na diagonal o barco anda o mesmo que reto (antes era √2 mais rápido).
- **Colisão**: a terra continua sendo pela célula. Se a próxima célula é terra, o barco tenta andar só no x ou só no y (desliza ao longo da costa, sem dano). Se não dá nenhum dos dois, bateu de frente: para e leva o dano de batida.
- **Pesca andando**: uma chance a cada célula de distância percorrida, igual a antes.
- Tempestade, reboque, morte e o puxão dos bosses continuam mexendo na célula; o barco vai para o meio dela.
- O cliente desenha o barco entre as células e a câmera desliza com ele; os bichos e os tiros continuam por célula.

### Clima

- Vale para o mapa todo e todo mundo vê igual. O servidor começa com tempo limpo; o primeiro clima vem de 3 a 6 min depois de ligar.
- Chuva ou neblina (meio a meio) duram de 2 a 4 min; depois o tempo fica limpo de 3 a 6 min e sorteia de novo.
- **Chuva**: a pesca rende 25% a mais (soma com a tempestade, que é um evento à parte).
- **Neblina**: só se vê barcos e bichos a até 16 células. O servidor nem manda os de longe.
- **Dia e noite**: o cliente calcula pelo `tick` do `S_STATE` (um dia = 600 s = 6000 ticks), então é a mesma hora para todos. O servidor não usa a hora para nada.

## Senhas

A senha vai pela rede só no `C_JOIN`. O servidor guarda no perfil um sal aleatório de 16 bytes e o hash PBKDF2-HMAC-SHA256 (4096 iterações, 32 bytes) da senha com esse sal; a senha em si não é guardada. No ESP32 o PBKDF2 é o do mbedTLS (API PSA); no servidor do PC é uma implementação em C puro que dá o mesmo resultado (`server/host/test_password.c` confere).

Sem HTTPS a senha viaja aberta no Wi-Fi. Serve para ninguém entrar com o seu nome, não para proteger uma senha que você usa em outro lugar.

## Mapa

O mapa **não** vai pela rede: os dois lados geram o mesmo oceano a partir da semente, usando só inteiros (`world.c` e `world.odin` fazem a mesma conta). O mundo tem 65536 × 65536 tiles (as coordenadas cabem num `u16`), em regiões de 128 × 128 centradas a cada 128 células, com o porto no meio. Ninguém guarda o mundo inteiro: o servidor e o cliente geram em chunks de 64 × 64 só o que fica perto dos barcos. Para conferir a conta, o servidor manda no `S_WELCOME` o checksum FNV-1a de algumas regiões de teste (perto do porto, no mar distante e no abismo). O cliente gera cada uma ao entrar e avisa no diário se alguma ficou diferente.

## Espécies

| Id | Espécie | Preço base | Bioma |
| --- | --- | --- | --- |
| 0 | Sardinha | $1 | raso |
| 1 | Camarão | $2 | raso |
| 2 | Caranguejo | $4 | raso |
| 3 | Robalo | $4 | água |
| 4 | Atum | $6 | água |
| 5 | Tartaruga | $12 | água |
| 6 | Polvo | $10 | fundo |
| 7 | Peixe-espada | $15 | fundo |
| 8 | Lula-gigante | $40 | fundo |

A coluna "Bioma" é o tipo de água onde a espécie vive. O bioma da região do mapa (Baía, Mangue, Arquipélago, Mar aberto, Recife, Abismo) muda as chances: no Mangue sai mais camarão e caranguejo, no Recife mais polvo e tartaruga, no Mar aberto mais atum, no Abismo mais lula-gigante (tabela `BIOME_PCT` em `fish.c`). O bioma também decide quantos cardumes e tubarões ficam em volta do barco.
