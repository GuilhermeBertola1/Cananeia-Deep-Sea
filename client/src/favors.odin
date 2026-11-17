package game

// Quadro de favores (passo 4c-2): a lista que chega no S_FAVORS, a janela do
// quadro (Q) e a de pedir um favor (P). As regras moram no servidor
// (game.c, "quadro de favores"); aqui só mostramos e mandamos os pedidos.

import "core:fmt"
import rl "vendor:raylib"

FAVOR_MAX :: 16
COLOR_FAVOR :: rl.Color{255, 170, 60, 255}

Favor :: struct {
	index:       u8, // o que vai no C_FAVOR_TAKE / C_FAVOR_CANCEL
	kind:        u8, // FAVOR_DELIVERY, FAVOR_ESCORT, FAVOR_RESCUE
	state:       u8, // FAVOR_OPEN, FAVOR_TAKEN
	species:     int,
	count:       int, // entrega: peixes; escolta: minutos
	reward:      u32,
	secs:        int, // até o prazo
	x, y:        i32,
	pct:         int, // andamento da escolta e do socorro
	poster_rep:  int,
	poster_buf:  [NAME_MAX_LEN]u8,
	poster:      string,
	helper_kind: u8, // FAVOR_HELPER_*
	helper_buf:  [NAME_MAX_LEN]u8,
	helper:      string,
}

Favor_Board :: struct {
	list:       [FAVOR_MAX]Favor,
	count:      int,
	my_rep:     int,
	board_open: bool, // janela do quadro (Q)
	cursor:     int,
	post_open:  bool, // janela de pedir (P)
	post_row:   int, // linha escolhida: 0 tipo, 1 espécie ou minutos, 2 quantidade, 3 recompensa
	post_kind:  u8,
	post_sp:    int,
	post_count: int,
	post_min:   int,
	post_cents: u32,
}

fv: Favor_Board

favor_kind_name :: proc(kind: u8) -> string {
	switch kind {
	case FAVOR_DELIVERY: return "entrega"
	case FAVOR_ESCORT: return "escolta"
	case FAVOR_RESCUE: return "socorro"
	}
	return "favor"
}

my_name :: proc() -> string {
	return s.players[s.my_id].name
}

favor_is_mine :: proc(f: ^Favor) -> bool {
	return f.poster == my_name()
}

favor_i_help :: proc(f: ^Favor) -> bool {
	return f.helper_kind == FAVOR_HELPER_PERSON && f.helper == my_name()
}

// S_FAVORS: i16 sua reputação, u8 n, n favores (formato em docs/protocol.md).
read_favors :: proc(r: ^Reader) {
	rep := int(read_i16(r))
	n := min(int(read_u8(r)), FAVOR_MAX)
	for i in 0 ..< n {
		f := &fv.list[i]
		f.index = read_u8(r)
		f.kind = read_u8(r)
		f.state = read_u8(r)
		f.species = int(read_u8(r))
		f.count = int(read_u8(r))
		f.reward = read_u32(r)
		f.secs = int(read_u16(r))
		f.x = i32(read_u16(r))
		f.y = i32(read_u16(r))
		f.pct = int(read_u8(r))
		f.poster_rep = int(read_i16(r))
		f.poster = read_name(r, f.poster_buf[:])
		f.helper_kind = read_u8(r)
		f.helper = read_name(r, f.helper_buf[:])
	}
	if !r.ok do return
	fv.my_rep = rep
	fv.count = n
	if fv.cursor >= fv.count do fv.cursor = max(fv.count - 1, 0)
}

// Eventos 49 a 55. `as_helper` (o campo quantidade) = 1 quando é com você como ajudante.
favor_event :: proc(ev: u8, kind: u8, as_helper: int, value: u32) {
	name := favor_kind_name(kind)
	switch ev {
	case EV_FAVOR_POSTED:
		add_log("Quadro: seu pedido de %s está no quadro, com %s em garantia.", name, money_text(value))
	case EV_FAVOR_TAKEN:
		if as_helper == 1 do add_log("Quadro: você aceitou um favor de %s. Recompensa: %s.", name, money_text(value))
		else do add_log("Quadro: aceitaram o seu pedido de %s!", name)
	case EV_FAVOR_DONE:
		play_sfx(.Coin)
		if as_helper == 1 {
			add_popup(COLOR_FAVOR, "Favor: +%s", money_text(value))
			add_log("Quadro: favor de %s cumprido! +%s e +1 de reputação.", name, money_text(value))
		} else {
			add_log("Quadro: seu pedido de %s foi cumprido.", name)
		}
	case EV_FAVOR_EXPIRED:
		if as_helper == 1 do add_log("Quadro: o prazo do %s acabou. Você perdeu 1 de reputação.", name)
		else do add_log("Quadro: ninguém cumpriu o seu %s a tempo. %s voltou para você.", name, money_text(value))
	case EV_FAVOR_REFUSED:
		// Aqui `kind` é o motivo (FAVOR_ERR_*).
		switch kind {
		case FAVOR_ERR_HAS_ONE: add_log("Quadro: você já tem um pedido aberto. X no quadro (Q) cancela.")
		case FAVOR_ERR_MONEY: add_log("Quadro: a recompensa tem que ser de $1 até o que você tem.")
		case FAVOR_ERR_PLACE: add_log("Quadro: entrega e escolta se pedem no cais; socorro, avariado no mar.")
		case FAVOR_ERR_FULL: add_log("Quadro: o quadro está cheio. Tente daqui a pouco.")
		case FAVOR_ERR_TAKE: add_log("Quadro: esse favor não dá para aceitar (é seu, já foi aceito ou você já tem um).")
		case: add_log("Quadro: pedido inválido.")
		}
	case EV_FAVOR_CANCELLED:
		if as_helper == 1 do add_log("Quadro: o favor de %s foi desfeito.", name)
		else do add_log("Quadro: seu pedido de %s foi cancelado.", name)
	case EV_FAVOR_FAILED:
		if as_helper == 1 do add_log("Quadro: quem você escoltava afundou. A escolta falhou.")
		else do add_log("Quadro: você afundou e a escolta falhou. A garantia voltou.")
	}
}

// O favor que eu aceitei (para o painel e o mapa), se tiver.
favor_helping :: proc() -> (^Favor, bool) {
	for i in 0 ..< fv.count {
		if favor_i_help(&fv.list[i]) do return &fv.list[i], true
	}
	return nil, false
}

// Para onde ir num favor: na escolta, o barco de quem pediu (se ele está à
// vista); no resto, o ponto que o servidor manda (o balcão ou o barco avariado).
favor_target :: proc(f: ^Favor) -> (i32, i32) {
	if f.kind == FAVOR_ESCORT {
		for b in s.boats[:s.boat_count] {
			if s.players[b.id].name == f.poster do return b.x, b.y
		}
	}
	return f.x, f.y
}

// Linha do painel: o favor que eu aceitei ou o meu pedido. Sem nenhum, não mostra nada.
favor_hud_line :: proc() -> (string, bool) {
	if f, ok := favor_helping(); ok {
		tx, ty := favor_target(f)
		dir, dist := compass(tx, ty)
		m, sec := f.secs / 60, f.secs % 60
		switch f.kind {
		case FAVOR_DELIVERY:
			return fmt.tprintf("Favor: %d %s p/ %s (%d:%02d): %d %s", f.count, species_name(f.species), f.poster, m, sec, dist, dir), true
		case FAVOR_ESCORT:
			return fmt.tprintf("Favor: escoltar %s %d%% (%d:%02d): %d %s", f.poster, f.pct, m, sec, dist, dir), true
		case FAVOR_RESCUE:
			return fmt.tprintf("Favor: socorrer %s %d%% (%d:%02d): %d %s", f.poster, f.pct, m, sec, dist, dir), true
		}
	}
	for i in 0 ..< fv.count {
		f := &fv.list[i]
		if !favor_is_mine(f) do continue
		return fmt.tprintf("Seu pedido de %s (%d:%02d): %s", favor_kind_name(f.kind), f.secs / 60, f.secs % 60, favor_status(f)), true
	}
	return "", false
}

// Teclas do quadro. Q abre e fecha o quadro; P a janela de pedir. Abrir uma
// fecha as janelas dos NPCs, para duas janelas não brigarem pelas mesmas teclas.
update_favor_keys :: proc() {
	if rl.IsKeyPressed(.Q) && !s.inv_open {
		was := fv.board_open
		close_npcs() // fecha também as janelas do quadro
		fv.board_open = !was
	}
	if rl.IsKeyPressed(.P) && !s.inv_open {
		was := fv.post_open
		close_npcs()
		fv.post_open = !was
		if fv.post_open do open_post()
	}
	if fv.board_open do update_board()
	else if fv.post_open do update_post()
}

close_favors :: proc() {
	fv.board_open = false
	fv.post_open = false
}

@(private = "file")
key_step :: proc(up, down: rl.KeyboardKey, alt_up, alt_down: rl.KeyboardKey) -> int {
	if rl.IsKeyPressed(up) || rl.IsKeyPressedRepeat(up) || rl.IsKeyPressed(alt_up) || rl.IsKeyPressedRepeat(alt_up) do return -1
	if rl.IsKeyPressed(down) || rl.IsKeyPressedRepeat(down) || rl.IsKeyPressed(alt_down) || rl.IsKeyPressedRepeat(alt_down) do return 1
	return 0
}

// W/S escolhe; Enter aceita; X cancela o seu ou desiste do que aceitou.
@(private = "file")
update_board :: proc() {
	if fv.count == 0 do return
	fv.cursor = (fv.cursor + key_step(.W, .S, .UP, .DOWN) + fv.count) % fv.count
	f := &fv.list[fv.cursor]
	if rl.IsKeyPressed(.ENTER) && f.state == FAVOR_OPEN && !favor_is_mine(f) do send_favor_take(f.index)
	if rl.IsKeyPressed(.X) && (favor_is_mine(f) || favor_i_help(f)) do send_favor_cancel(f.index)
}

// Abre a janela de pedir já no tipo que dá para pedir aqui.
@(private = "file")
open_post :: proc() {
	fv.post_row = 0
	if fv.post_kind == 0 {
		fv.post_kind = FAVOR_DELIVERY
		fv.post_count = 5
		fv.post_min = 5
		fv.post_cents = 2000
	}
	if s.broken && !s.at_dock && !s.at_village do fv.post_kind = FAVOR_RESCUE
	else if fv.post_kind == FAVOR_RESCUE do fv.post_kind = FAVOR_DELIVERY
}

// Linhas da janela de pedir para o tipo escolhido: 0 tipo, 1 espécie ou minutos, 2 quantidade, 3 recompensa.
@(private = "file")
post_rows :: proc() -> []int {
	@(static) delivery := [4]int{0, 1, 2, 3}
	@(static) escort := [3]int{0, 1, 3}
	@(static) rescue := [2]int{0, 3}
	switch fv.post_kind {
	case FAVOR_ESCORT: return escort[:]
	case FAVOR_RESCUE: return rescue[:]
	}
	return delivery[:]
}

// W/S escolhe a linha, A/D muda o valor (Shift: de 10 em 10), Enter pede.
@(private = "file")
update_post :: proc() {
	rows := post_rows()
	fv.post_row = clamp(fv.post_row, 0, len(rows) - 1)
	fv.post_row = (fv.post_row + key_step(.W, .S, .UP, .DOWN) + len(rows)) % len(rows)
	d := key_step(.A, .D, .LEFT, .RIGHT)
	big := rl.IsKeyDown(.LEFT_SHIFT) || rl.IsKeyDown(.RIGHT_SHIFT)
	if d != 0 {
		switch rows[fv.post_row] {
		case 0:
			fv.post_kind = u8((int(fv.post_kind) - 1 + d + 3) % 3 + 1)
			fv.post_row = 0
		case 1:
			if fv.post_kind == FAVOR_ESCORT do fv.post_min = clamp(fv.post_min + d, 1, 15)
			else do fv.post_sp = (fv.post_sp + d + FISH_COUNT) % FISH_COUNT
		case 2:
			fv.post_count = clamp(fv.post_count + d * (10 if big else 1), 1, 50)
		case 3:
			cents := int(fv.post_cents) + d * (1000 if big else 100)
			fv.post_cents = u32(clamp(cents, 100, 1_000_000))
		}
	}
	if rl.IsKeyPressed(.ENTER) {
		a := u8(fv.post_sp)
		if fv.post_kind == FAVOR_ESCORT do a = u8(fv.post_min)
		send_favor_post(fv.post_kind, a, u8(fv.post_count), fv.post_cents)
		fv.post_open = false
	}
}

@(private = "file")
favor_title :: proc(f: ^Favor) -> string {
	switch f.kind {
	case FAVOR_DELIVERY: return fmt.tprintf("ENTREGA %d %s", f.count, species_name(f.species))
	case FAVOR_ESCORT: return fmt.tprintf("ESCOLTA %d min", f.count)
	case FAVOR_RESCUE: return "SOCORRO"
	}
	return "FAVOR"
}

@(private = "file")
favor_status :: proc(f: ^Favor) -> string {
	if f.state == FAVOR_OPEN do return "aberto"
	who := f.helper
	if f.helper_kind == FAVOR_HELPER_NPC do who = fmt.tprintf("~ %s", f.helper)
	if f.kind == FAVOR_DELIVERY do return fmt.tprintf("aceito por %s", who)
	return fmt.tprintf("aceito por %s, %d%%", who, f.pct)
}

draw_favor_board :: proc() {
	world_w := f32(rl.GetScreenWidth() - PANEL_W)
	w: f32 = 760
	h: f32 = 500
	x := (world_w - w) / 2
	y := (f32(rl.GetScreenHeight()) - h) / 2
	rl.DrawRectangleV({x, y}, {w, h}, COLOR_PANEL)
	rl.DrawRectangleLinesEx({x, y, w, h}, 2, COLOR_FAVOR)
	cx := x + 20
	cy := y + 16
	text("QUADRO DE FAVORES", cx, cy, 20, COLOR_FAVOR)
	rep := fmt.tprintf("sua reputação: %+d", fv.my_rep)
	text(rep, x + w - 20 - text_width(rep, 20), cy, 20, COLOR_INK)
	cy += 34
	if fv.count == 0 {
		text("Ninguém pediu nada ainda. P pede um favor.", cx, cy, 20, COLOR_QUIET)
	}
	for i in 0 ..< fv.count {
		if cy > y + h - 70 do break
		f := &fv.list[i]
		mine, helping := favor_is_mine(f), favor_i_help(f)
		color := COLOR_ACCENT if mine || helping else (COLOR_INK if f.state == FAVOR_OPEN else COLOR_QUIET)
		if i == fv.cursor do rl.DrawRectangleV({x + 8, cy - 4}, {w - 16, 50}, {255, 255, 255, 18})
		text(favor_title(f), cx, cy, 20, color)
		right := fmt.tprintf("%s  %d:%02d", money_text(f.reward), f.secs / 60, f.secs % 60)
		text(right, x + w - 20 - text_width(right, 20), cy, 20, color)
		dir, dist := compass(f.x, f.y)
		who := "você" if mine else fmt.tprintf("%s (%+d)", f.poster, f.poster_rep)
		text(fmt.tprintf("de %s · %d %s · %s", who, dist, dir, favor_status(f)), cx + 20, cy + 24, 10, COLOR_QUIET)
		cy += 52
	}
	f_ok := fv.count > 0
	hint := "W/S escolhe  Enter aceita  X cancela o seu / desiste  P pede  Q fecha"
	if f_ok {
		f := &fv.list[fv.cursor]
		if favor_is_mine(f) do hint = "Este é o seu. X cancela (se alguém já aceitou, a recompensa vai para ele e você perde 1 de reputação)"
		else if favor_i_help(f) do hint = "Você aceitou este. X desiste (perde 1 de reputação)"
	}
	text(hint, cx, y + h - 26, 10, COLOR_QUIET)
}

draw_favor_post :: proc() {
	world_w := f32(rl.GetScreenWidth() - PANEL_W)
	w: f32 = 560
	h: f32 = 300
	x := (world_w - w) / 2
	y := (f32(rl.GetScreenHeight()) - h) / 2
	rl.DrawRectangleV({x, y}, {w, h}, COLOR_PANEL)
	rl.DrawRectangleLinesEx({x, y, w, h}, 2, COLOR_FAVOR)
	cx := x + 20
	cy := y + 16
	text("PEDIR UM FAVOR", cx, cy, 20, COLOR_FAVOR)
	cy += 36
	rows := post_rows()
	for row, i in rows {
		label, value: string
		switch row {
		case 0:
			label, value = "Tipo", favor_kind_name(fv.post_kind)
		case 1:
			if fv.post_kind == FAVOR_ESCORT do label, value = "Minutos", fmt.tprintf("%d", fv.post_min)
			else do label, value = "Espécie", species_name(fv.post_sp)
		case 2:
			label, value = "Quantidade", fmt.tprintf("%d", fv.post_count)
		case 3:
			label, value = "Recompensa", money_text(fv.post_cents)
		}
		color := COLOR_ACCENT if i == fv.post_row else COLOR_INK
		text(label, cx, cy, 20, color)
		text(fmt.tprintf("< %s >", value), cx + 180, cy, 20, color)
		cy += 30
	}
	cy += 10
	place := "Pede no cais de um balcão (porto ou vila)."
	if fv.post_kind == FAVOR_RESCUE do place = "Só com o barco avariado, no mar."
	text(place, cx, cy, 10, COLOR_QUIET)
	text("A recompensa sai agora e fica em garantia até cumprirem ou o prazo acabar.", cx, cy + 14, 10, COLOR_QUIET)
	text("W/S escolhe  A/D muda (Shift: de 10 em 10)  Enter pede  P fecha", cx, y + h - 26, 10, COLOR_QUIET)
}
