package game

// Estado do cliente e o laço de cada quadro. O cliente não decide nada:
// manda a direção e os pedidos de venda, e desenha o que o servidor contar.

import "core:fmt"
import "core:strings"
import rl "vendor:raylib"

MAX_PLAYERS :: 72 // 8 pessoas + até 64 pescadores NPC (igual ao game.h do servidor)
MAX_SCHOOLS :: 288
RANK_SIZE :: 10
MAX_SHOTS :: 32
MAX_MARKS :: 157 // cardumes (até 120 perto do barco) + bags e coroas (32) + a sereia + o forte + 3 vilas
PEDDLER_ITEMS :: 2
MAX_PREDATORS :: 40 // o servidor manda no máximo 40 bichos (PRED_SEND_MAX)
BOTO_HELP :: 6 // igual ao game.c: boto a até 6 células ajuda a pescar
BOTO_GRUDGE_SECS :: 600 // atirou num boto: eles fogem de você por 10 min
LOOT_SLOTS :: 4
CROWN_BOUNTY_CENTS :: 2500 // o mercenário paga $25 por coroa
LOG_SIZE :: 6

Screen :: enum {
	Join,
	Playing,
}

Net_Status :: enum {
	Closed,
	Connecting,
	Open,
}

Player_Info :: struct {
	name_buf: [NAME_MAX_LEN]u8,
	name:     string,
	color:    u8,
	npc:      bool, // pescador NPC ou pirata do servidor (não é gente)
	pirate:   bool, // pirata (desde a v18)
	strategy: u8,   // NPC: índice em NPC_STRATEGY_NAMES; pirata: em PIRATE_ARM_NAMES
}

Boat :: struct {
	id:     u8,
	x, y:   i32,
	fx, fy: u8, // onde dentro da célula (0 a 255; 128 = no meio)
	angle:  u8, // proa: 0 = leste, 64 = sul, 128 = oeste, 192 = norte
	look:   u8,
	hp_pct: u8, // vida em %, para a barrinha em cima do barco
}

Loot :: struct {
	kind:      u8, // LOOT_NONE, LOOT_BAG ou LOOT_CROWN
	fish:      int,
	owner_buf: [NAME_MAX_LEN]u8,
	owner_len: int,
}

// Nome de quem morreu e deixou o saque.
loot_owner :: proc(l: ^Loot) -> string {
	return string(l.owner_buf[:l.owner_len])
}

School :: struct {
	x, y:       i32,
	r, species: u8,
}

Mark :: struct {
	x, y:          i32,
	kind, species: u8,
}

// Tubarão ou navio fantasma perto do barco.
Predator :: struct {
	kind:   u8, // PRED_SHARK, PRED_GHOST, PRED_BOTO, PRED_JELLY, PRED_BARRACUDA, PRED_GATOR ou PRED_ORCA
	x, y:   i32,
	hp_pct: u8,
}

// O evento do mundo que está acontecendo (kind = WORLD_NONE quando não tem).
World_Event :: struct {
	kind:   u8,
	x, y:   i32,
	radius: i32,
	secs:   int, // segundos que faltam
	dx, dy: i32, // vento da tempestade
}

// O boss no mar (kind = BOSS_NONE quando não tem). Vem para todo mundo, perto ou longe.
Boss :: struct {
	kind:       u8,
	x, y:       i32,
	radius:     i32, // o corpo: tiro a até `radius` células do centro acerta
	hp, hp_max: int,
	secs:       int, // segundos até ele ir embora
	attack:     int, // 1 enquanto está batendo (o desenho fica vermelho)
	move:       u8, // BMOVE_* do golpe de agora
	stage:      u8, // BSTAGE_*
	phase:      int, // 1, ou 2 abaixo de metade da vida
	tx, ty:     i32, // onde o golpe vai bater
}

// Catálogo do mascate da vila onde o barco está (vem no S_CATALOG).
Offer :: struct {
	item:  Item, // base = ITEM_NONE: já vendido
	price: u32,  // centavos
}

Catalog :: struct {
	village:       int,
	secs:          int, // segundos até a troca
	offers:        [PEDDLER_ITEMS]Offer,
	quest_species: int,
	quest_count:   int,
	quest_done:    bool, // você já entregou neste catálogo
	ok:            bool, // false até chegar o catálogo da vila onde o barco está
}

Rank_Entry :: struct {
	name_buf: [NAME_MAX_LEN]u8,
	name:     string,
	money:    u32,
	online:   bool,
}

Log_Line :: struct {
	buf:  [128]u8,
	text: string,
	time: f64,
}

Popup :: struct {
	buf:   [48]u8,
	text:  string,
	color: rl.Color,
	time:  f64,
}

State :: struct {
	screen:        Screen,
	net:           Net_Status,
	offline:       bool, // desktop sem servidor: só navegar
	url:           string,
	name_buf:      [NAME_MAX_LEN]u8,
	name_len:      int,
	pass_buf:      [PASSWORD_MAX_LEN]u8,
	pass_len:      int,
	typing_pass:   bool,
	join_message:  string,

	// mundo
	seed:          u32,
	map_ready:     bool, // já tem semente; os tiles vêm do cache de chunks (chunks.odin)
	map_mismatch:  bool,
	minimap:       Map_View, // janela em volta do barco, no painel
	bigmap:        Map_View, // janela maior, com menos detalhe (tecla M)

	// eu
	my_id:         u8,
	x, y:          i32,
	fx, fy:        u8, // onde dentro da célula (0 a 255; 128 = no meio)
	angle:         u16, // proa: 0 = leste, 16384 = sul (65536 = volta inteira)
	speed_q:       int, // velocidade em 1/16 de célula/s
	pos:           [2]f32, // onde o barco é desenhado, em células (anda liso entre os estados)
	boat_pos:      [MAX_PLAYERS][2]f32, // o mesmo para os outros barcos
	money:         u32,
	capacity:      int,
	speed:         int,
	vel:           int,
	at_dock:       bool,
	hp, hp_max:    int,
	broken:        bool,
	safe:          bool, // zona segura: ninguém atira nem toma tiro
	at_mermaid:    bool, // perto da pedra da sereia
	at_village:    bool, // no cais de uma vila: vende e conserta
	at_armory:     bool, // no cais do forte do armeiro
	catalog:       Catalog,
	grabbed:       bool, // preso por um tentáculo: não anda
	mad:           bool, // louco perto do Cthulhu: o leme está invertido
	stock_pct:     int,  // peixe que sobrou na região onde o barco está (0 a 100)
	weather:       u8,   // WEATHER_*: igual para todo mundo
	weather_secs:  int,  // segundos até o clima mudar
	reload:        int,  // ticks até poder atirar de novo
	kills, deaths: int,
	loot:          [LOOT_SLOTS]Loot,
	has_mission:   bool,
	mission_buf:   [NAME_MAX_LEN]u8, // nome do alvo da missão da sereia
	mission_len:   int,
	boat_level:    [PART_COUNT]int,
	hold:          [FISH_COUNT]int,
	bag:           [BAG_SIZE]Item,
	stats:         [STAT_COUNT]int, // do barco: base + itens equipados
	online:        int,
	tick:          u32,
	input_dx:      i8,
	input_dy:      i8,
	fire_tick:     u32, // tick do último tiro mandado, para não mandar dois no mesmo
	offline_move:  f32,

	// o que o servidor mostra
	players:       [MAX_PLAYERS]Player_Info,
	boats:         [MAX_PLAYERS]Boat,
	boat_count:    int,
	schools:       [MAX_SCHOOLS]School,
	school_count:  int,
	shots:         [MAX_SHOTS][2]i32,
	shot_count:    int,
	marks:         [MAX_MARKS]Mark,
	mark_count:    int,
	predators:     [MAX_PREDATORS]Predator,
	pred_count:    int,
	boto_grudge:   f64, // até quando os botos estão bravos com você (rl.GetTime)
	next_puff:     f64, // quando o boto por perto respira de novo (rl.GetTime)
	orca_seen:     f64, // a última vez que tinha orca na tela
	pirate_seen:   f64, // e pirata
	world:         World_Event,
	boss:          Boss,
	rank:          [RANK_SIZE]Rank_Entry,
	rank_count:    int,
	prices:        [FISH_COUNT]int, // do balcão mais perto (o servidor escolhe)

	// interface
	shop_open:     bool,
	yard_open:     bool,
	armory_open:   bool,
	peddler_open:  bool,
	inv_open:      bool,
	merc_open:     bool,
	mermaid_open:  bool,
	mech_open:     bool,
	mech_cursor:   int,
	mech_first:    int, // item marcado no mecânico: índice + 1 (0 = nenhum)
	inv_cursor:    int,
	discard_armed: bool, // apertou X uma vez: o próximo X joga fora
	big_map:       bool,
	bigmap_rect:   rl.Rectangle, // onde o mapa grande foi desenhado (para o clique)
	waypoints:     [WAYPOINT_COUNT][2]i32, // x, y de cada waypoint; (0, 0) = vazio
	wp_follow:     int, // waypoint que o HUD segue: número (1 a 8), 0 = nenhum
	log:           [LOG_SIZE]Log_Line,
	log_count:     int,
	popups:        [8]Popup,
	popup_next:    int,
	wake:          [10][2]i32, // rastro do barco
	wake_next:     int,
}

s: State

init :: proc() {
	rl.SetConfigFlags({.WINDOW_RESIZABLE, .VSYNC_HINT})
	rl.InitWindow(1280, 720, "Cananeia Deep Sea")
	rl.SetTargetFPS(60)
	rl.SetExitKey(.KEY_NULL) // Esc fecha a loja, não o jogo
	render_init()
	sound_init()
	s.url = net_default_url()
	for &p, i in s.prices do p = SPECIES[i].price_cents
	s.capacity = 150
	s.speed = 5
	s.hp, s.hp_max = 100, 100
}

should_run :: proc() -> bool {
	when ODIN_OS == .JS {
		return true
	} else {
		return !rl.WindowShouldClose()
	}
}

update :: proc() {
	sound_update()
	switch s.screen {
	case .Join:
		update_join()
	case .Playing:
		update_playing()
	}

	rl.BeginDrawing()
	rl.ClearBackground(COLOR_BG)
	switch s.screen {
	case .Join:
		draw_join()
	case .Playing:
		draw_world()
		draw_hud()
		if s.shop_open do draw_shop()
		if s.yard_open do draw_shipyard()
		if s.armory_open do draw_armory()
		if s.peddler_open do draw_peddler()
		if s.merc_open do draw_mercenary()
		if s.mermaid_open do draw_mermaid()
		if s.mech_open do draw_mechanic()
		if fv.board_open do draw_favor_board()
		if fv.post_open do draw_favor_post()
		if s.inv_open do draw_inventory()
		if s.big_map do draw_big_map()
	}
	rl.EndDrawing()
	free_all(context.temp_allocator)
	chunks_next_frame()
}

shutdown :: proc() {
	sound_shutdown()
	rl.CloseWindow()
}

// --- tela de entrada ---------------------------------------------------------

@(private = "file")
update_join :: proc() {
	// As teclas vão para o campo que está com o cursor.
	buf := s.pass_buf[:] if s.typing_pass else s.name_buf[:]
	length := &s.pass_len if s.typing_pass else &s.name_len
	for ch := rl.GetCharPressed(); ch != 0; ch = rl.GetCharPressed() {
		if ch < 32 || ch > 126 do continue // só ASCII, por enquanto
		if length^ < len(buf) {
			buf[length^] = u8(ch)
			length^ += 1
		}
	}
	if (rl.IsKeyPressed(.BACKSPACE) || rl.IsKeyPressedRepeat(.BACKSPACE)) && length^ > 0 do length^ -= 1
	if s.url != "" && (rl.IsKeyPressed(.TAB) || rl.IsKeyPressed(.UP) || rl.IsKeyPressed(.DOWN)) do s.typing_pass = !s.typing_pass

	name := strings.trim_space(string(s.name_buf[:s.name_len]))
	if !rl.IsKeyPressed(.ENTER) || len(name) == 0 || s.net == .Connecting do return
	if !s.typing_pass && s.url != "" {
		s.typing_pass = true // Enter no nome pula para a senha
		return
	}
	if s.url != "" && s.pass_len < PASSWORD_MIN_LEN {
		// join_message precisa ser texto fixo: o que o tprintf devolve some no fim do quadro.
		s.join_message = "A senha precisa ter pelo menos 4 caracteres."
		return
	}
	if s.net == .Open {
		send_join(name, string(s.pass_buf[:s.pass_len]))
	} else if net_connect(s.url) {
		s.net = .Connecting
		s.join_message = "Conectando..."
	} else {
		start_offline()
	}
}

@(private = "file")
start_offline :: proc() {
	s.offline = true
	s.join_message = ""
	welcome(1337)
	s.x, s.y = DOCK_X, DOCK_Y + 2
	s.fx, s.fy = 128, 128 // sem servidor o barco anda de célula em célula, sempre no meio
	s.players[0].name = string(s.name_buf[:s.name_len])
	add_log("Modo offline: sem servidor, só dá para navegar.")
}

// --- jogando -------------------------------------------------------------------

// Alguma janela aberta (NPC, quadro de favores ou inventário): o barco não anda nem atira.
menu_open :: proc() -> bool {
	return s.shop_open || s.yard_open || s.inv_open || s.merc_open || s.mermaid_open || s.mech_open || s.armory_open || s.peddler_open || fv.board_open || fv.post_open
}

// Fecha as janelas dos NPCs e as do quadro de favores. O inventário fica como está.
close_npcs :: proc() {
	close_favors()
	s.shop_open = false
	s.yard_open = false
	s.armory_open = false
	s.peddler_open = false
	s.merc_open = false
	s.mermaid_open = false
	s.mech_open = false
}

@(private = "file")
// Avisos pelo som de quem está por perto (passo 10 da v1.3): o boto que nada
// do lado respira de tempos em tempos, e a orca e o pirata que aparecem na
// tela tocam um aviso (só se não estavam na tela há um tempo, para não repetir).
ORCA_CUE_GAP :: 30 // segundos sem orca na tela para avisar de novo
PIRATE_CUE_GAP :: 60

@(private = "file")
watch_sightings :: proc() {
	now := rl.GetTime()
	boto, orca := false, false
	for p in s.predators[:s.pred_count] {
		if p.kind == PRED_BOTO && abs(p.x - s.x) <= BOTO_HELP && abs(p.y - s.y) <= BOTO_HELP do boto = true
		if p.kind == PRED_ORCA do orca = true
	}
	if boto && now >= s.next_puff {
		if s.next_puff > 0 do play_sfx(.Puff) // o primeiro só marca a hora
		s.next_puff = now + 3 + f64(rl.GetRandomValue(0, 40)) / 10
	}
	if orca {
		if now - s.orca_seen > ORCA_CUE_GAP do play_sfx(.Orca)
		s.orca_seen = now
	}
	pirate := -1
	for b in s.boats[:s.boat_count] do if s.players[b.id].pirate do pirate = int(b.id)
	if pirate >= 0 {
		if now - s.pirate_seen > PIRATE_CUE_GAP {
			play_sfx(.Pirate)
			add_popup(COLOR_PIRATE, "Pirata à vista!")
			add_log("Pirata à vista: %s! Ele caça quem está sozinho, fraco ou com o porão cheio.", s.players[pirate].name)
		}
		s.pirate_seen = now
	}
}

update_playing :: proc() {
	watch_sightings()
	if rl.IsKeyPressed(.I) {
		s.inv_open = !s.inv_open
		close_npcs()
		s.discard_armed = false
	}
	if s.inv_open do update_inventory()
	update_favor_keys()
	dx, dy: i8
	if !menu_open() {
		if rl.IsKeyDown(.A) || rl.IsKeyDown(.LEFT) do dx -= 1
		if rl.IsKeyDown(.D) || rl.IsKeyDown(.RIGHT) do dx += 1
		if rl.IsKeyDown(.W) || rl.IsKeyDown(.UP) do dy -= 1
		if rl.IsKeyDown(.S) || rl.IsKeyDown(.DOWN) do dy += 1
	}
	if dx != s.input_dx || dy != s.input_dy {
		s.input_dx, s.input_dy = dx, dy
		send_input(dx, dy)
	}
	if s.offline do offline_move(dx, dy)

	// Tiro: clique (ou Espaço) atira na célula do mouse. Segurando, atira de
	// novo assim que a recarga acaba. Quem confere tudo é o servidor.
	if !menu_open() && !s.big_map && !s.offline {
		pressed := rl.IsMouseButtonPressed(.LEFT) || rl.IsKeyPressed(.SPACE)
		held := rl.IsMouseButtonDown(.LEFT) || rl.IsKeyDown(.SPACE)
		_, _, armed := equipped_weapon()
		if pressed && !armed {
			add_log("Sem arma! Equipe um arpão, mosquete ou canhão no inventário (I).")
		} else if pressed && s.safe {
			add_log("Zona segura: perto do porto ninguém atira.")
		} else if held && armed && !s.safe && s.reload == 0 && s.tick != s.fire_tick {
			if mx, my, ok := mouse_cell(); ok {
				send_fire(mx, my)
				s.fire_tick = s.tick
				play_sfx(.Shot)
			}
		}
	}

	if rl.IsKeyPressed(.M) do s.big_map = !s.big_map
	// Mapa grande aberto: clique marca ou apaga um waypoint, 1 a 8 escolhe qual
	// seguir (o mesmo número de novo para de seguir).
	if s.big_map && !menu_open() {
		if rl.IsMouseButtonPressed(.LEFT) do click_big_map()
		for i in 0 ..< WAYPOINT_COUNT {
			if rl.IsKeyPressed(rl.KeyboardKey(int(rl.KeyboardKey.ONE) + i)) do s.wp_follow = 0 if s.wp_follow == i + 1 else i + 1
		}
	}
	if rl.IsKeyPressed(.N) do add_log("Som ligado." if toggle_sound() else "Som desligado. N liga de novo.")
	// E fala com quem está perto: o lojista no cais, a sereia na pedra dela.
	if rl.IsKeyPressed(.E) && !s.inv_open {
		if s.shop_open || s.mermaid_open {
			close_npcs()
		} else if s.at_dock || s.at_village {
			close_npcs()
			s.shop_open = true
		} else if s.at_mermaid {
			close_npcs()
			s.mermaid_open = true
		} else {
			add_log("O lojista (L) fica no cais (H) do porto.")
		}
	}
	if rl.IsKeyPressed(.U) && !s.inv_open {
		if s.yard_open {
			s.yard_open = false
		} else if s.at_dock {
			close_npcs()
			s.yard_open = true
		} else if s.at_village {
			add_log("A vila não tem estaleiro, mas o lojista conserta: E e depois R.")
		} else {
			add_log("O estaleiro (E) fica no cais (H) do porto.")
		}
	}
	if rl.IsKeyPressed(.B) && !s.inv_open {
		if s.merc_open {
			s.merc_open = false
		} else if s.at_dock {
			close_npcs()
			s.merc_open = true
		} else {
			add_log("O mercenário (M) fica no cais (H) do porto.")
		}
	}
	if rl.IsKeyPressed(.C) && !s.inv_open {
		if s.mech_open {
			s.mech_open = false
		} else if s.at_dock {
			close_npcs()
			s.mech_open = true
			s.mech_first = 0
		} else {
			add_log("O mecânico (C) fica no porto, atrás do lojista.")
		}
	}
	// F: o armeiro, no forte dele, ou o mascate, no cais de uma vila.
	if rl.IsKeyPressed(.F) && !s.inv_open {
		if s.armory_open || s.peddler_open {
			s.armory_open = false
			s.peddler_open = false
		} else if s.at_armory {
			close_npcs()
			s.armory_open = true
		} else if s.at_village {
			close_npcs()
			s.peddler_open = true
		} else if mx, my, ok := armory_spot(); ok {
			dir, dist := compass(mx, my)
			add_log("O armeiro (A) fica num forte a %d células para %s.", dist, dir)
		}
	}
	if rl.IsKeyPressed(.ESCAPE) {
		close_npcs()
		s.big_map = false
		s.inv_open = false
	}
	if s.shop_open {
		for i in 0 ..< FISH_COUNT {
			if rl.IsKeyPressed(rl.KeyboardKey(int(rl.KeyboardKey.ONE) + i)) do send_sell(u8(i))
		}
		if rl.IsKeyPressed(.T) do send_sell(FISH_NONE)
		if rl.IsKeyPressed(.R) && s.at_village do send_repair()
	}
	if s.yard_open {
		for part in 0 ..< PART_COUNT {
			if rl.IsKeyPressed(rl.KeyboardKey(int(rl.KeyboardKey.ONE) + part)) do send_upgrade(u8(part))
		}
		if rl.IsKeyPressed(.R) do send_repair()
	}
	if s.armory_open {
		for i in 0 ..< ARMORY_OFFERS {
			if rl.IsKeyPressed(rl.KeyboardKey(int(rl.KeyboardKey.ONE) + i)) do send_buy(SHOP_ARMORY, u8(i))
		}
	}
	if s.peddler_open && s.catalog.ok {
		for i in 0 ..< PEDDLER_ITEMS {
			if rl.IsKeyPressed(rl.KeyboardKey(int(rl.KeyboardKey.ONE) + i)) do send_buy(u8(SHOP_VILLAGE + s.catalog.village), u8(i))
		}
		if rl.IsKeyPressed(.G) do send_deliver()
	}
	if s.merc_open && rl.IsKeyPressed(.T) do send_merc()
	if s.mech_open do update_mechanic()
	if s.mermaid_open {
		if rl.IsKeyPressed(.G) do send_mermaid(MERMAID_TALK)
		if rl.IsKeyPressed(.X) && s.has_mission do send_mermaid(MERMAID_GIVE_UP)
	}
	if !s.at_dock && !s.at_village do s.shop_open = false
	if !s.at_dock {
		s.yard_open = false
		s.merc_open = false
		s.mech_open = false
	}
	if !s.at_mermaid do s.mermaid_open = false
	if !s.at_armory do s.armory_open = false
	if !s.at_village {
		s.peddler_open = false
		s.catalog.ok = false // o da próxima vila chega quando o barco encostar
	}
}

// Mecânico: W/S escolhem, Enter marca o primeiro item e Enter no segundo
// manda juntar. Enter de novo no marcado desmarca.
@(private = "file")
update_mechanic :: proc() {
	step := 0
	if rl.IsKeyPressed(.W) || rl.IsKeyPressed(.UP) || rl.IsKeyPressedRepeat(.W) || rl.IsKeyPressedRepeat(.UP) do step = -1
	if rl.IsKeyPressed(.S) || rl.IsKeyPressed(.DOWN) || rl.IsKeyPressedRepeat(.S) || rl.IsKeyPressedRepeat(.DOWN) do step = 1
	if step != 0 do s.mech_cursor = (s.mech_cursor + step + BAG_SIZE) % BAG_SIZE
	if !rl.IsKeyPressed(.ENTER) || s.bag[s.mech_cursor].base == ITEM_NONE do return
	if s.mech_first == 0 {
		s.mech_first = s.mech_cursor + 1
		return
	}
	if s.mech_first == s.mech_cursor + 1 {
		s.mech_first = 0
		return
	}
	if s.bag[s.mech_first - 1].base != s.bag[s.mech_cursor].base {
		add_log("Mecânico: \"Só junto dois itens do mesmo tipo, marujo.\"")
		return
	}
	send_combine(u8(s.mech_first - 1), u8(s.mech_cursor))
	s.mech_first = 0
}

// Inventário aberto: W/S escolhem o item, Enter equipa, X duas vezes joga fora.
@(private = "file")
update_inventory :: proc() {
	step := 0
	if rl.IsKeyPressed(.W) || rl.IsKeyPressed(.UP) || rl.IsKeyPressedRepeat(.W) || rl.IsKeyPressedRepeat(.UP) do step = -1
	if rl.IsKeyPressed(.S) || rl.IsKeyPressed(.DOWN) || rl.IsKeyPressedRepeat(.S) || rl.IsKeyPressedRepeat(.DOWN) do step = 1
	if step != 0 {
		s.inv_cursor = (s.inv_cursor + step + BAG_SIZE) % BAG_SIZE
		s.discard_armed = false
	}
	if s.bag[s.inv_cursor].base == ITEM_NONE {
		s.discard_armed = false
		return
	}
	if rl.IsKeyPressed(.ENTER) || rl.IsKeyPressed(.SPACE) do send_equip(u8(s.inv_cursor))
	if rl.IsKeyPressed(.X) {
		if s.discard_armed do send_discard(u8(s.inv_cursor))
		s.discard_armed = !s.discard_armed
	}
}

// Sem servidor, o próprio cliente anda com o barco (mesma regra do servidor).
@(private = "file")
offline_move :: proc(dx, dy: i8) {
	if dx == 0 && dy == 0 {s.offline_move = 0; return}
	s.offline_move += f32(s.speed) * rl.GetFrameTime()
	for s.offline_move >= 1 {
		s.offline_move -= 1
		nx, ny := s.x + i32(dx), s.y + i32(dy)
		if tile_is_sailable(tile_at(nx, ny)) {
			s.x, s.y = nx, ny
			remember_wake()
		}
	}
	s.at_dock = abs(s.x - DOCK_X) <= 1 && abs(s.y - DOCK_Y) <= 1
}

tile_at :: proc(x, y: i32) -> Tile {return chunks_tile(x, y)}

// --- movimento liso -----------------------------------------------------------------
// O servidor manda a posição 10 vezes por segundo; a tela desenha 60. Para o barco
// não andar aos trancos, cada quadro ele anda um pedaço do caminho até onde o servidor
// disse que está. A posição é em células com fração: 10.0 = no meio da célula 10.

// Onde o servidor diz que o barco está (célula + fração, 128 = meio da célula).
@(private = "file")
target_pos :: proc(x, y: i32, fx, fy: u8) -> [2]f32 {
	return {f32(x) + (f32(fx) - 128) / 256, f32(y) + (f32(fy) - 128) / 256}
}

// Chega perto do alvo: a cada quadro anda uma parte da distância que falta (mais
// rápido quanto mais longe). Pulos grandes (morreu, foi rebocado) vão direto.
@(private = "file")
follow :: proc(pos: ^[2]f32, target: [2]f32, dt: f32) {
	d := target - pos^
	if abs(d.x) > 3 || abs(d.y) > 3 {
		pos^ = target
		return
	}
	pos^ += d * min(1, dt * 12)
}

smooth_boats :: proc() {
	dt := rl.GetFrameTime()
	follow(&s.pos, target_pos(s.x, s.y, s.fx, s.fy), dt)
	for b in s.boats[:s.boat_count] do follow(&s.boat_pos[b.id], target_pos(b.x, b.y, b.fx, b.fy), dt)
}

// --- conferência do mapa ------------------------------------------------------------
// O cliente gera o mapa sozinho (chunks.odin). Para saber se ficou igual ao do
// servidor, o S_WELCOME traz o checksum de algumas regiões de teste (perto do
// porto, no mar distante e no abismo), e o cliente gera e confere cada uma ao entrar.

@(private = "file")
check_probes :: proc(r: ^Reader, seed: u32) {
	s.map_mismatch = false
	n := int(read_u8(r))
	for _ in 0 ..< n {
		rx, ry := i32(read_u16(r)), i32(read_u16(r))
		sum := read_u32(r)
		if !r.ok do return
		if world_region_checksum(rx, ry, seed) != sum do s.map_mismatch = true
	}
	if s.map_mismatch do add_log("ATENÇÃO: mapa diferente do servidor!")
}

@(private = "file")
remember_wake :: proc() {
	s.wake[s.wake_next] = {s.x, s.y}
	s.wake_next = (s.wake_next + 1) % len(s.wake)
}

add_log :: proc(format: string, args: ..any) {
	if s.log_count == LOG_SIZE {
		for i in 1 ..< LOG_SIZE {
			s.log[i - 1] = s.log[i]
			s.log[i - 1].text = string(s.log[i - 1].buf[:len(s.log[i].text)])
		}
		s.log_count -= 1
	}
	line := &s.log[s.log_count]
	line.text = fmt.bprintf(line.buf[:], format, ..args)
	line.time = rl.GetTime()
	s.log_count += 1
}

add_popup :: proc(color: rl.Color, format: string, args: ..any) {
	p := &s.popups[s.popup_next]
	s.popup_next = (s.popup_next + 1) % len(s.popups)
	p.text = fmt.bprintf(p.buf[:], format, ..args)
	p.color = color
	p.time = rl.GetTime()
}

money_text :: proc(cents: u32) -> string {
	return fmt.tprintf("$%d,%02d", cents / 100, cents % 100)
}

// Nome de quem a sereia mandou afundar.
mission_target :: proc() -> string {
	return string(s.mission_buf[:s.mission_len])
}

// Onde fica o forte do armeiro (vem nas marcas do minimapa).
armory_spot :: proc() -> (x, y: i32, ok: bool) {
	for m in s.marks[:s.mark_count] {
		if m.kind == MARK_ARMORY do return m.x, m.y, true
	}
	return 0, 0, false
}

// Espécie preferida da vila em cujo cais o barco está (vem na marca do minimapa).
village_fav :: proc() -> (int, bool) {
	for m in s.marks[:s.mark_count] {
		if m.kind == MARK_VILLAGE && abs(m.x - s.x) <= 1 && abs(m.y - s.y) <= 1 do return int(m.species), true
	}
	return 0, false
}

// Nome do bicho com artigo, para o registro ("o tubarão", "a orca").
pred_name :: proc(kind: int) -> string {
	switch kind {
	case PRED_GHOST: return "o navio fantasma"
	case PRED_BOTO: return "o boto"
	case PRED_JELLY: return "a água-viva"
	case PRED_BARRACUDA: return "a barracuda"
	case PRED_GATOR: return "o jacaré"
	case PRED_ORCA: return "a orca"
	}
	return "o tubarão"
}

// Quem atacou: um jogador, um bicho (KILLER_PREDATOR + tipo) ou um boss (KILLER_BOSS + tipo).
attacker_name :: proc(id: int) -> string {
	if id == KILLER_PREDATOR + PRED_SHARK do return "Um tubarão"
	if id == KILLER_PREDATOR + PRED_GHOST do return "O navio fantasma"
	if id == KILLER_PREDATOR + PRED_JELLY do return "Uma água-viva"
	if id == KILLER_PREDATOR + PRED_GATOR do return "Um jacaré"
	if id == KILLER_PREDATOR + PRED_ORCA do return "Uma orca"
	if id == KILLER_BOSS + BOSS_MEGALODON do return "O Megalodon"
	if id == KILLER_BOSS + BOSS_KRAKEN do return "O Kraken"
	if id == KILLER_BOSS + BOSS_CTHULHU do return "O Cthulhu"
	return player_name(id)
}

player_name :: proc(id: int) -> string {
	return s.players[id].name if id >= 0 && id < MAX_PLAYERS else "Alguém"
}

hold_count :: proc() -> int {
	n := 0
	for h in s.hold do n += h
	return n
}

// --- rede ----------------------------------------------------------------------

on_net_open :: proc() {
	s.net = .Open
	s.join_message = ""
	send_join(strings.trim_space(string(s.name_buf[:s.name_len])), string(s.pass_buf[:s.pass_len]))
}

on_net_close :: proc() {
	s.net = .Closed
	s.screen = .Join
	close_npcs()
	s.inv_open = false
	s.input_dx, s.input_dy = 0, 0
	s.join_message = "Conexão perdida. Aperte Enter para tentar de novo."
}

@(private = "file")
welcome :: proc(seed: u32) {
	if !s.map_ready || seed != s.seed {
		// Semente nova: esquece os chunks e os mapas desenhados (mesma semente: reaproveita).
		s.seed = seed
		chunks_reset(seed)
		s.minimap.built = false
		s.bigmap.built = false
		s.map_ready = true
	}
	s.screen = .Playing
}

on_net_message :: proc(data: []u8) {
	r := reader(data)
	switch read_u8(&r) {
	case S_WELCOME:
		s.my_id = read_u8(&r)
		seed := read_u32(&r)
		_ = read_u32(&r) // largura e altura: fixas (MAP_W e MAP_H)
		_ = read_u32(&r)
		_ = read_u8(&r) // ticks por segundo
		if !r.ok do return
		welcome(seed)
		check_probes(&r, seed)

	case S_ERROR:
		switch read_u8(&r) {
		case ERR_BAD_NAME: s.join_message = "Nome inválido."
		case ERR_NAME_ONLINE: s.join_message = "Esse capitão já está no mar. Use outro nome."
		case ERR_FULL: s.join_message = "Servidor lotado. Tente mais tarde."
		case ERR_VERSION: s.join_message = "Versão do jogo diferente do servidor. Recarregue a página."
		case ERR_BAD_PASSWORD: s.join_message = "A senha precisa ter de 4 a 32 caracteres, sem acento."
		case ERR_WRONG_PASSWORD:
			s.join_message = "Senha errada para esse capitão."
			s.pass_len = 0
			s.typing_pass = true
		}
		s.screen = .Join

	case S_STATE:
		read_state(&r)

	case S_PLAYER:
		id := read_u8(&r)
		color := read_u8(&r)
		npc := read_u8(&r)
		strategy := read_u8(&r)
		if !r.ok || id >= MAX_PLAYERS do return
		p := &s.players[id]
		p.color = color
		p.npc = npc != 0
		p.pirate = npc == 2
		p.strategy = strategy
		p.name = read_name(&r, p.name_buf[:])

	case S_EVENT:
		kind := read_u8(&r)
		species := int(read_u8(&r))
		count := int(read_u16(&r))
		value := read_u32(&r)
		if !r.ok do return
		switch kind {
		case EV_CATCH:
			play_sfx(.Catch)
			add_popup(SPECIES[species].color, "+%d %s", count, species_name(species))
			add_log("+%d %s", count, species_name(species))
		case EV_SOLD:
			play_sfx(.Coin)
			add_popup(COLOR_ACCENT, "+%s", money_text(value))
			add_log("Vendeu %d peixe(s) por %s.", count, money_text(value))
		case EV_HOLD_FULL:
			add_log("Porão cheio! Volte ao porto para vender.")
		case EV_NOTHING_TO_SELL:
			add_log("Lojista: \"Não tem nada disso no seu porão, marujo.\"")
		case EV_WELCOME:
			add_log("Bem-vindo, %s! No cais (H), aperte E para falar com o lojista (L).", s.players[s.my_id].name)
		case EV_ITEM:
			play_sfx(.Item)
			// No baú, `species` é o tipo do item e `count` a raridade.
			if item_is_unique(u8(species)) {
				// Também chega assim a arma única de quem mais bateu no boss.
				add_popup(rarity_color(u8(count)), "%s!", item_name(u8(species)))
				add_log("Arma única! O %s é seu. Equipe no inventário (I).", item_name(u8(species)))
			} else {
				add_popup(rarity_color(u8(count)), "Baú! %s", item_name(u8(species)))
				add_log("Baú! %s (%s). Aperte I para ver.", item_name(u8(species)), rarity_name(u8(count)))
			}
		case EV_BAG_FULL:
			if s.armory_open || s.peddler_open {
				add_log("A bolsa está cheia. Jogue algo fora (I) antes de comprar.")
			} else {
				add_log("Achou um baú, mas a bolsa está cheia. Jogue algo fora (I).")
			}
		case EV_CRASH:
			play_sfx(.Hurt)
			add_popup({255, 107, 107, 255}, "-%d vida", count)
			add_log("Bateu na costa! -%d de vida, sobrou %d. Perto da terra, vá devagar.", count, value)
		case EV_BROKEN:
			add_log("Barco avariado! Só anda devagar. Conserte no estaleiro (U) do porto.")
		case EV_UPGRADED:
			play_sfx(.Item)
			add_popup(COLOR_ACCENT, "%s nível %d!", part_name(species), count + 1)
			add_log("Estaleiro: %s agora é nível %d, por %s.", part_name(species), count + 1, money_text(value))
		case EV_REPAIRED:
			who := "Lojista da vila" if s.at_village else "Estaleiro"
			add_log("%s: consertou %d de vida por %s.", who, count, money_text(value))
		case EV_NO_MONEY:
			who := "Estaleiro"
			if s.mech_open do who = "Mecânico"
			if s.armory_open do who = "Armeiro"
			if s.peddler_open do who = "Mascate"
			add_log("%s: \"Isso custa %s, marujo. Volte com o dinheiro.\"", who, money_text(value))
		case EV_HIT:
			play_sfx(.Hit)
			// Nos tiros, `species` é o id do outro jogador.
			add_log("Acertou %s! -%d, sobrou %d de vida.", player_name(species), count, value)
		case EV_HURT:
			play_sfx(.Hurt)
			add_popup({255, 107, 107, 255}, "-%d vida", count)
			add_log("%s te acertou! -%d de vida, sobrou %d.", attacker_name(species), count, value)
		case EV_SAFE_ZONE:
			add_log("Zona segura: perto do porto ninguém atira.")
		case EV_KILL:
			if s.players[species].pirate do break // quem conta é o EV_PIRATE_SUNK, logo antes
			play_sfx(.Sink)
			add_popup(COLOR_ACCENT, "Afundou %s!", player_name(species))
			add_log("Você afundou %s! A bag e a coroa ficaram boiando.", player_name(species))
		case EV_DIED:
			play_sfx(.Sink)
			add_log("%s afundou seu barco! %d peixe(s) ficaram na bag. Você voltou ao porto.", attacker_name(species), count)
			if species < MAX_PLAYERS && s.players[species].pirate && count > 0 {
				add_log("O pirata vai atrás da sua bag. Volte rápido, ou ele fica com os peixes!")
			}
		case EV_PIRATE_SUNK:
			play_sfx(.Coin)
			add_popup(COLOR_ACCENT, "+%s", money_text(value))
			add_log("Afundou o pirata %s! O porto paga %s, e o saque dele ficou boiando.", player_name(species), money_text(value))
		case EV_LOOT:
			play_sfx(.Item)
			what := "bag" if species == LOOT_BAG else "coroa"
			if count == 1 {
				add_log("Recuperou sua %s!", what)
			} else {
				add_popup(COLOR_ACCENT, "+%s", what)
				add_log("Pegou uma %s! Veja no inventário (I).", what)
			}
		case EV_LOOT_FULL:
			add_log("O barco já carrega %d saques: não cabe mais nenhum.", LOOT_SLOTS)
		case EV_MERC:
			if value > 0 {
				add_popup(COLOR_ACCENT, "+%s", money_text(value))
				play_sfx(.Coin)
			}
			add_log("Mercenário: \"Passei %d peixe(s) para o seu porão e paguei %s pelas coroas.\"", count, money_text(value))
			if species == 1 do add_log("O porão encheu e o resto ficou na bag. Venda os peixes e volte.")
		case EV_MERC_NOTHING:
			if species == 1 {
				add_log("Mercenário: \"Seu porão está cheio. Venda os peixes primeiro.\"")
			} else {
				add_log("Mercenário: \"Sem bag nem coroa, sem negócio.\"")
			}
		case EV_SPIN_WAIT:
			add_log("Sereia: \"Volte daqui a %d segundos, marujo.\"", value)
		case EV_SPIN_STEAL:
			play_sfx(.Hurt)
			if value > 0 {
				add_popup({255, 107, 107, 255}, "-%s", money_text(value))
				add_log("A sereia te encantou com a voz e levou %s!", money_text(value))
			} else {
				add_log("A sereia tentou te roubar, mas seu bolso estava vazio.")
			}
		case EV_SPIN_MISSION:
			add_popup(COLOR_MERMAID, "Missão: %s", mission_target())
			add_log("Sereia: \"Afunde %s e me traga a coroa. Eu encanto um item seu.\"", mission_target())
		case EV_HUNTED:
			play_sfx(.Alert)
			add_popup({255, 107, 107, 255}, "Caçado!")
			add_log("A sereia mandou %s atrás da sua coroa. Cuidado no mar aberto!", player_name(species))
		case EV_SPIN_NOTHING:
			add_log("A sereia só cantou. Que voz!")
		case EV_MISSION_WAIT:
			add_log("Sereia: \"Cadê a coroa de %s? Afunde o barco e pegue a coroa no mar.\"", mission_target())
		case EV_ENCHANT:
			play_sfx(.Item)
			// No encanto, `species` é o tipo do item e `count` o nível novo.
			add_popup(COLOR_MERMAID, "%s +%d!", item_name(u8(species)), count)
			add_log("A sereia encantou seu %s: agora é +%d. Veja no inventário (I).", item_name(u8(species)), count)
		case EV_NOTHING_TO_ENCHANT:
			add_log("Sereia: \"Não tenho o que encantar. Traga um item na bolsa.\"")
		case EV_MISSION_GIVE_UP:
			add_log("Você desistiu da missão da sereia.")
		case EV_COMBINED:
			play_sfx(.Item)
			// No mecânico, `species` é o tipo do item novo e `count` a raridade.
			add_popup(rarity_color(u8(count)), "%s %s!", item_name(u8(species)), rarity_name(u8(count)))
			add_log("Mecânico: \"Pronto! %s %s, por %s.\"", item_name(u8(species)), rarity_name(u8(count)), money_text(value))
		case EV_BOUGHT:
			// No armeiro e no mascate, `species` é o tipo do item e `count` a raridade.
			play_sfx(.Item)
			add_popup(rarity_color(u8(count)), "%s %s!", item_name(u8(species)), rarity_name(u8(count)))
			add_log("Comprou %s %s por %s. Equipe no inventário (I).", item_name(u8(species)), rarity_name(u8(count)), money_text(value))
		case EV_SOLD_OUT:
			add_log("Mascate: \"Esse já foi, marujo. Volte na próxima troca.\"")
		case EV_CATALOG:
			play_sfx(.Alert)
			add_popup(COLOR_PEDDLER, "Mascates com mercadoria nova!")
			add_log("Os mascates das vilas trocaram a mercadoria. Próxima troca em %d min.", count)
		case EV_QUEST_DONE:
			play_sfx(.Coin)
			add_popup(COLOR_PEDDLER, "Encomenda: +%s", money_text(value))
			add_log("Mascate: \"Encomenda certinha!\" %d %s por %s, e um baú.", count, species_name(species), money_text(value))
		case EV_QUEST_WAIT:
			add_log("Mascate: \"Essa você já me entregou. Volte na próxima troca.\"")
		case EV_QUEST_MISSING:
			add_log("Mascate: \"Preciso de %d %s, e você só tem %d.\"", count, species_name(species), value)
		case EV_FAVOR_POSTED ..= EV_FAVOR_FAILED:
			favor_event(kind, u8(species), count, value)
		case EV_CANT_COMBINE:
			add_log("Mecânico: \"Só junto dois itens do mesmo tipo, marujo.\"")
		case EV_BITTEN:
			switch species {
			case PRED_JELLY: play_sfx(.Sting)
			case PRED_GATOR: play_sfx(.Snap)
			case: play_sfx(.Hurt)
			}
			add_popup({255, 107, 107, 255}, "-%d vida", count)
			switch species {
			case PRED_JELLY:
				add_log("Queimadura de água-viva! -%d de vida, sobrou %d. Saia da mancha.", count, value)
			case PRED_GATOR:
				add_log("Bote de jacaré! -%d de vida, sobrou %d. Cuidado no raso do mangue.", count, value)
			case PRED_ORCA:
				add_log("Uma orca te mordeu! -%d de vida, sobrou %d. Ferida, ela foge.", count, value)
			case:
				add_log("Um tubarão te mordeu! -%d de vida, sobrou %d. Fuja para o raso!", count, value)
			}
		case EV_FISH_STOLEN:
			play_sfx(.Steal)
			add_popup({255, 107, 107, 255}, "-1 %s", species_name(species))
			add_log("Uma barracuda roubou 1 %s do porão! Afaste o cardume ou fuja.", species_name(species))
		case EV_PREDATOR_HIT:
			play_sfx(.Hit)
			switch species {
			case PRED_BOTO:
				s.boto_grudge = rl.GetTime() + BOTO_GRUDGE_SECS
				add_log("Você acertou um boto! Os botos vão fugir de você por 10 min.")
			case:
				add_log("Acertou %s! -%d, sobrou %d de vida.", pred_name(species), count, value)
			}
		case EV_PREDATOR_KILL:
			if species == PRED_BOTO {
				play_sfx(.Hurt)
				s.boto_grudge = rl.GetTime() + BOTO_GRUDGE_SECS
				add_popup({255, 107, 107, 255}, "-%s", money_text(value))
				add_log("Você matou um boto! Multa de %s e -%d de reputação.", money_text(value), count)
				break
			}
			if species == PRED_JELLY {
				add_log("Uma água-viva a menos.")
				break
			}
			play_sfx(.Coin)
			add_popup(COLOR_ACCENT, "+%s", money_text(value))
			switch species {
			case PRED_GHOST:
				add_log("O navio fantasma afundou! Você deu %d de dano e ficou com %s e um baú.", count, money_text(value))
			case PRED_SHARK:
				add_log("Afundou um tubarão! O porto paga %s pela barbatana.", money_text(value))
			case:
				add_log("Pegou %s! O porto paga %s.", pred_name(species), money_text(value))
			}
		case EV_WORLD_START:
			play_sfx(.Alert)
			// `value` traz onde: x nos 16 bits de baixo, y nos de cima.
			dir, dist := compass(i32(value & 0xFFFF), i32(value >> 16))
			add_popup(world_color(u8(species)), "%s!", world_name(u8(species)))
			switch species {
			case WORLD_STORM:
				add_log("Tempestade a %d células (%s)! Pesca em dobro, mas o vento empurra e o casco sofre.", dist, dir)
			case WORLD_SQUID:
				add_log("Maré de lulas a %d células (%s)! Lula-gigante por %d s.", dist, dir, count)
			case WORLD_GHOST:
				add_log("Navio fantasma a %d células (%s)! Juntem-se para afundá-lo.", dist, dir)
			}
		case EV_WORLD_END:
			switch species {
			case WORLD_STORM: add_log("A tempestade passou.")
			case WORLD_SQUID: add_log("A maré de lulas acabou.")
			case WORLD_GHOST: add_log("O navio fantasma se foi.")
			}
		case EV_BOSS_START:
			play_sfx(.Alert)
			// Igual ao evento do mundo: `value` = x + y × 65536, `count` = segundos.
			dir, dist := compass(i32(value & 0xFFFF), i32(value >> 16))
			add_popup(boss_color(u8(species)), "%s!", boss_name(u8(species)))
			switch species {
			case BOSS_MEGALODON:
				add_log("O Megalodon apareceu a %d células (%s)! Cuidado com a investida.", dist, dir)
			case BOSS_KRAKEN:
				add_log("O Kraken emergiu a %d células (%s)! Bata de longe: os tentáculos alcançam %d.", dist, dir, KRAKEN_REACH)
			case BOSS_CTHULHU:
				add_log("Cthulhu despertou a %d células (%s)! Perto dele, o leme enlouquece.", dist, dir)
			}
			add_log("Juntem-se! Quem der mais dano leva a arma única. %d s para afundá-lo.", count)
		case EV_BOSS_HIT:
			play_sfx(.Hit)
			add_log("Acertou o %s! -%d, sobrou %d de vida.", boss_name(u8(species)), count, value)
		case EV_BOSS_END:
			play_sfx(.Sink)
			// `count` 1 = afundou; `value` = id de quem levou a arma + 1.
			if count == 0 {
				add_log("O %s voltou para o fundo do mar.", boss_name(u8(species)))
			} else if value > 0 {
				add_log("O %s afundou! %s levou a arma única.", boss_name(u8(species)), player_name(int(value) - 1))
			} else {
				add_log("O %s afundou!", boss_name(u8(species)))
			}
		case EV_BOSS_REWARD:
			play_sfx(.Coin)
			add_popup(COLOR_ACCENT, "+%s", money_text(value))
			add_log("Sua parte do prêmio: %s por %d de dano.", money_text(value), count)
		case EV_WEATHER:
			play_sfx(.Alert)
			// `espécie` = o clima novo, `quantidade` = quantos segundos ele dura.
			switch species {
			case WEATHER_CLEAR:
				add_log("O tempo abriu.")
			case WEATHER_RAIN:
				add_popup(COLOR_SCHOOL, "Chuva!")
				add_log("Começou a chover: o peixe sobe e a pesca rende 25%% a mais por %d s.", count)
			case WEATHER_FOG:
				add_popup(COLOR_QUIET, "Neblina!")
				add_log("Neblina! Por %d s só dá para ver barcos e bichos bem perto.", count)
			}
		}


	case S_RANK:
		n := int(read_u8(&r))
		s.rank_count = 0
		for _ in 0 ..< min(n, RANK_SIZE) {
			e := &s.rank[s.rank_count]
			e.money = read_u32(&r)
			e.online = read_u8(&r) != 0
			e.name = read_name(&r, e.name_buf[:])
			if !r.ok do break
			s.rank_count += 1
		}

	case S_MARKS:
		n := int(read_u8(&r))
		s.mark_count = 0
		for _ in 0 ..< min(n, MAX_MARKS) {
			m := Mark{x = i32(read_u16(&r)), y = i32(read_u16(&r)), kind = read_u8(&r), species = read_u8(&r)}
			if !r.ok do break
			s.marks[s.mark_count] = m
			s.mark_count += 1
		}

	case S_PRICES:
		_ = read_u8(&r) // qual balcão: 0 = porto, 1 + v = vila v (o cliente não precisa)
		for &p in s.prices do p = int(read_u16(&r))
	

	case S_INVENTORY:
		// Lê tudo numa cópia e só troca se a mensagem veio inteira.
		n := int(read_u8(&r))
		bag: [BAG_SIZE]Item
		for i in 0 ..< n {
			it := read_item(&r)
			if i < BAG_SIZE do bag[i] = it
		}
		stats: [STAT_COUNT]int
		for &v in stats do v = int(read_i16(&r))
		kills, deaths := int(read_u16(&r)), int(read_u16(&r))
		loot: [LOOT_SLOTS]Loot
		n = int(read_u8(&r))
		for i in 0 ..< n {
			kind, fish := read_u8(&r), int(read_u16(&r))
			name_buf: [NAME_MAX_LEN]u8
			owner := read_name(&r, name_buf[:])
			if i < LOOT_SLOTS do loot[i] = Loot{kind = kind, fish = fish, owner_buf = name_buf, owner_len = len(owner)}
		}
		has_mission := read_u8(&r) != 0
		mission_buf: [NAME_MAX_LEN]u8
		mission := read_name(&r, mission_buf[:])
		if !r.ok do return
		s.bag, s.stats = bag, stats
		s.kills, s.deaths = kills, deaths
		s.loot = loot
		s.has_mission, s.mission_buf, s.mission_len = has_mission, mission_buf, len(mission)

	case S_BOAT:
		levels: [PART_COUNT]int
		for &l in levels do l = int(read_u8(&r))
		if !r.ok do return
		s.boat_level = levels

	case S_FAVORS:
		read_favors(&r)

	case S_WAYPOINTS:
		n := int(read_u8(&r))
		for i in 0 ..< n {
			x, y := i32(read_u16(&r)), i32(read_u16(&r))
			if r.ok && i < WAYPOINT_COUNT do s.waypoints[i] = {x, y}
		}

	case S_CATALOG:
		c := Catalog{village = int(read_u8(&r)), secs = int(read_u16(&r))}
		n := int(read_u8(&r))
		for i in 0 ..< n {
			o := Offer{item = read_item(&r), price = read_u32(&r)}
			if i < PEDDLER_ITEMS do c.offers[i] = o
		}
		c.quest_species = int(read_u8(&r))
		c.quest_count = int(read_u8(&r))
		c.quest_done = read_u8(&r) != 0
		if !r.ok do return
		c.ok = true
		s.catalog = c
	}
}

// Um item como vem na rede (17 bytes), no S_INVENTORY e no S_CATALOG.
@(private = "file")
read_item :: proc(r: ^Reader) -> Item {
	it := Item{base = read_u8(r), rarity = read_u8(r), equipped = read_u8(r), enchant = read_u8(r)}
	for &a in it.affix do a = read_u8(r)
	for &v in it.stats do v = int(read_i16(r))
	return it
}

@(private = "file")
read_state :: proc(r: ^Reader) {
	s.tick = read_u32(r)
	x, y := i32(read_u16(r)), i32(read_u16(r))
	if x != s.x || y != s.y {
		s.x, s.y = x, y
		remember_wake()
	}
	s.fx, s.fy = read_u8(r), read_u8(r)
	s.angle = read_u16(r)
	s.speed_q = int(read_u16(r))
	s.money = read_u32(r)
	s.capacity = int(read_u16(r))
	s.speed = int(read_u8(r))
	s.vel = int(read_u8(r))
	flags := read_u8(r)
	s.at_dock = flags & STATE_AT_DOCK != 0
	s.broken = flags & STATE_BROKEN != 0
	s.safe = flags & STATE_SAFE != 0
	s.at_mermaid = flags & STATE_AT_MERMAID != 0
	s.at_village = flags & STATE_AT_VILLAGE != 0
	s.grabbed = flags & STATE_GRABBED != 0
	s.mad = flags & STATE_MAD != 0
	s.at_armory = flags & STATE_AT_ARMORY != 0
	s.hp = int(read_u16(r))
	s.hp_max = int(read_u16(r))
	s.reload = int(read_u8(r))
	for &h in s.hold do h = int(read_u16(r))
	s.online = int(read_u8(r))

	n := int(read_u8(r))
	s.boat_count = 0
	for _ in 0 ..< min(n, MAX_PLAYERS) {
		b := Boat{id = read_u8(r), x = i32(read_u16(r)), y = i32(read_u16(r))}
		b.fx, b.fy, b.angle = read_u8(r), read_u8(r), read_u8(r)
		b.look, b.hp_pct = read_u8(r), read_u8(r)
		if !r.ok || b.id >= MAX_PLAYERS do break
		s.boats[s.boat_count] = b
		s.boat_count += 1
	}

	n = int(read_u8(r))
	s.school_count = 0
	for _ in 0 ..< min(n, MAX_SCHOOLS) {
		sc := School{x = i32(read_u16(r)), y = i32(read_u16(r)), r = read_u8(r), species = read_u8(r)}
		if !r.ok do break
		s.schools[s.school_count] = sc
		s.school_count += 1
	}

	n = int(read_u8(r))
	s.shot_count = 0
	for _ in 0 ..< min(n, MAX_SHOTS) {
		shot := [2]i32{i32(read_u16(r)), i32(read_u16(r))}
		if !r.ok do break
		s.shots[s.shot_count] = shot
		s.shot_count += 1
	}

	// Desde a v7: estoque da região, bichos e o evento do mundo.
	s.stock_pct = int(read_u8(r))
	n = int(read_u8(r))
	s.pred_count = 0
	for _ in 0 ..< min(n, MAX_PREDATORS) {
		p := Predator{kind = read_u8(r), x = i32(read_u16(r)), y = i32(read_u16(r)), hp_pct = read_u8(r)}
		if !r.ok do break
		s.predators[s.pred_count] = p
		s.pred_count += 1
	}
	ev := World_Event{kind = read_u8(r), x = i32(read_u16(r)), y = i32(read_u16(r)), radius = i32(read_u8(r))}
	ev.secs = int(read_u16(r))
	ev.dx = i32(i8(read_u8(r)))
	ev.dy = i32(i8(read_u8(r)))
	if r.ok do s.world = ev

	// Desde a v8: o boss.
	bs := Boss{kind = read_u8(r), x = i32(read_u16(r)), y = i32(read_u16(r)), radius = i32(read_u8(r))}
	bs.hp = int(read_u16(r))
	bs.hp_max = int(read_u16(r))
	bs.secs = int(read_u16(r))
	bs.attack = int(read_u8(r))
	// Desde a v14: o golpe, a etapa, a fase e onde ele vai bater.
	bs.move = read_u8(r)
	bs.stage = read_u8(r)
	bs.phase = int(read_u8(r))
	bs.tx = i32(read_u16(r))
	bs.ty = i32(read_u16(r))
	if r.ok && bs.phase == 2 && s.boss.phase == 1 && bs.kind == s.boss.kind {
		add_log("%s está furioso! Golpes mais rápidos, e um golpe novo.", boss_name(bs.kind))
	}
	if r.ok do s.boss = bs

	// Desde a v9: o clima.
	weather := read_u8(r)
	weather_secs := int(read_u16(r))
	if r.ok do s.weather, s.weather_secs = weather, weather_secs
}
