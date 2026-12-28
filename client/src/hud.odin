package game

// Interface por cima do mundo: painel lateral, minimapa, diário de bordo,
// loja do lojista e a tela de entrada.

import "core:fmt"
import "core:math"
import "core:strings"
import rl "vendor:raylib"

MINIMAP_SIZE :: 256 // tamanho do minimapa na tela, em pixels
MINIMAP_CELLS :: 512 // o minimapa mostra 512x512 células em volta do barco (1 pixel = 2x2)
BIGMAP_CELLS :: 2048 // o mapa grande mostra 2048x2048 células (1 pixel = 4x4)

cstr :: proc(str: string) -> cstring {
	return strings.clone_to_cstring(str, context.temp_allocator)
}

// --- minimapa --------------------------------------------------------------------

minimap_color :: proc(t: Tile) -> rl.Color {
	#partial switch t {
	case .Deep: return {10, 26, 56, 255}
	case .Water: return {24, 66, 122, 255}
	case .Shallow: return {56, 136, 168, 255}
	}
	return TILE_STYLE[t].fg
}

COLOR_WAYPOINT :: rl.Color{255, 120, 220, 255}

// Um pedaço do mapa desenhado numa textura, 1 pixel a cada `step` células.
// A tela mostra `cells` x `cells` células centradas no barco, mas a textura
// cobre um pouco mais (`margin` de cada lado, com o canto em ox, oy): assim o
// mapa desliza junto com o barco e só é redesenhado quando ele chega perto da
// beirada da textura.
Map_View :: struct {
	tex:         rl.Texture2D,
	ox, oy:      i32, // canto da textura no mundo
	cells, step: i32, // células visíveis e células por pixel
	tex_cells:   i32, // células que a textura cobre (cells + 2 * margin)
	built:       bool,
}

@(private = "file")
map_view_follow :: proc(v: ^Map_View, cells, step: i32) {
	margin := cells / 8 // 64 células no minimapa
	tex_cells := cells + 2 * margin
	// O centro da textura anda de margin em margin; o barco nunca fica a mais
	// de margin / 2 dele, então a parte visível cabe sempre dentro da textura.
	ox := (s.x + margin / 2) / margin * margin - tex_cells / 2
	oy := (s.y + margin / 2) / margin * margin - tex_cells / 2
	if v.built && v.ox == ox && v.oy == oy && v.tex_cells == tex_cells do return
	v.ox, v.oy, v.cells, v.step, v.tex_cells = ox, oy, cells, step, tex_cells
	map_view_build(v)
}

// Gera os pixels direto com world_tile_at (sem passar pelo cache de chunks,
// para não expulsar do cache os chunks da tela) e manda para a textura.
@(private = "file")
map_view_build :: proc(v: ^Map_View) {
	side := v.tex_cells / v.step
	pixels := make([]rl.Color, int(side * side), context.temp_allocator)
	for py in 0 ..< side {
		for px in 0 ..< side {
			x, y := v.ox + px * v.step, v.oy + py * v.step
			color := rl.Color{0, 0, 0, 255} // fora do mapa
			if x >= 0 && y >= 0 && x < MAP_W && y < MAP_H do color = minimap_color(world_tile_at(x, y, s.seed))
			pixels[py * side + px] = color
		}
	}
	if v.built {
		rl.UpdateTexture(v.tex, raw_data(pixels)) // mesmo tamanho: só troca os pixels
		return
	}
	if v.tex.id != 0 do rl.UnloadTexture(v.tex) // semente nova
	img := rl.Image {
		data    = raw_data(pixels),
		width   = side,
		height  = side,
		mipmaps = 1,
		format  = .UNCOMPRESSED_R8G8B8A8,
	}
	v.tex = rl.LoadTextureFromImage(img)
	v.built = true
}

// Desenha a janela v na tela em (sx, sy) com size x size pixels, mais os
// pontos (marcas, barcos, bichos). O scissor corta o que cai fora da janela.
@(private = "file")
draw_map_at :: proc(v: ^Map_View, sx, sy, size: f32) {
	// Canto da parte visível no mundo: o barco fica sempre no meio.
	wx, wy := s.x - v.cells / 2, s.y - v.cells / 2
	step := f32(v.step)
	src := rl.Rectangle{f32(wx - v.ox) / step, f32(wy - v.oy) / step, f32(v.cells) / step, f32(v.cells) / step}
	rl.DrawTexturePro(v.tex, src, {sx, sy, size, size}, {}, 0, rl.WHITE)
	rl.BeginScissorMode(i32(sx), i32(sy), i32(size), i32(size))
	defer rl.EndScissorMode()
	k := size / f32(v.cells)
	// (x, y) daqui para baixo é onde a célula (0, 0) do mundo cairia na tela.
	x, y := sx - f32(wx) * k, sy - f32(wy) * k
	dot :: proc(x, y, k: f32, cx, cy: i32, r: f32, color: rl.Color) {
		rl.DrawRectangleV({x + f32(cx) * k - r, y + f32(cy) * k - r}, {r * 2, r * 2}, color)
	}
	for m in s.marks[:s.mark_count] {
		switch m.kind {
		case MARK_SCHOOL: dot(x, y, k, m.x, m.y, max(1, k), COLOR_SCHOOL)
		case MARK_BAG: dot(x, y, k, m.x, m.y, max(2, 1.5 * k), COLOR_BAG)
		case MARK_CROWN: dot(x, y, k, m.x, m.y, max(2, 1.5 * k), COLOR_ACCENT)
		case MARK_MERMAID: dot(x, y, k, m.x, m.y, max(2, 2 * k), COLOR_MERMAID)
		case MARK_VILLAGE: dot(x, y, k, m.x, m.y, max(2, 2 * k), COLOR_VILLAGE)
		case MARK_ARMORY: dot(x, y, k, m.x, m.y, max(2, 2 * k), COLOR_ARMORY)
		}
	}
	// Evento do mundo: um círculo do tamanho da área. Bichos perto do barco: pontinhos.
	if s.world.kind != WORLD_NONE {
		center := rl.Vector2{x + f32(s.world.x) * k, y + f32(s.world.y) * k}
		rl.DrawCircleLinesV(center, max(3, f32(s.world.radius) * k), world_color(s.world.kind))
	}
	for p in s.predators[:s.pred_count] {
		color := COLOR_SHARK
		switch p.kind {
		case PRED_GHOST: color = COLOR_GHOST
		case PRED_BOTO: color = COLOR_BOTO
		case PRED_JELLY: color = COLOR_JELLY
		case PRED_BARRACUDA: color = COLOR_BARRACUDA
		case PRED_GATOR: color = COLOR_GATOR
		case PRED_ORCA: color = COLOR_ORCA
		}
		dot(x, y, k, p.x, p.y, max(1, k), color)
	}
	// Boss: um quadrado grande piscando, para todo mundo achar.
	if s.boss.kind != BOSS_NONE && int(rl.GetTime() * 4) % 2 == 0 {
		dot(x, y, k, s.boss.x, s.boss.y, max(3, 3 * k), boss_color(s.boss.kind))
	}
	dot(x, y, k, PORT_X, PORT_Y, max(2, 2 * k), COLOR_ACCENT)
	// Waypoints: quadrado rosa (o que o HUD segue pisca); no mapa grande, com o número.
	for w, i in s.waypoints {
		if w[0] == 0 && w[1] == 0 do continue
		color := COLOR_WAYPOINT
		if s.wp_follow == i + 1 && int(rl.GetTime() * 3) % 2 == 0 do color = rl.WHITE
		dot(x, y, k, w[0], w[1], max(3, 2 * k), color)
		if v == &s.bigmap do text(fmt.tprintf("%d", i + 1), x + f32(w[0]) * k + 5, y + f32(w[1]) * k - 6, 10, color)
	}
	// Favores: o que você aceitou e os pedidos de socorro em aberto, em laranja.
	for &f in fv.list[:fv.count] {
		rescue := f.kind == FAVOR_RESCUE && f.state == FAVOR_OPEN && !favor_is_mine(&f)
		if !rescue && !favor_i_help(&f) do continue
		fx, fy := favor_target(&f)
		dot(x, y, k, fx, fy, max(3, 2 * k), COLOR_FAVOR)
	}
	for b in s.boats[:s.boat_count] {
		p := s.players[b.id]
		// NPC é um ponto menor, para gente se destacar no minimapa (pirata não: tem que aparecer).
		dot(x, y, k, b.x, b.y, max(1.5 if p.npc && !p.pirate else 2, 1.5 * k), boat_color(p))
	}
	if int(rl.GetTime() * 3) % 2 == 0 do dot(x, y, k, s.x, s.y, max(2, 2 * k), rl.WHITE)
}

// Cardume mais perto, para o jogador saber para onde ir.
@(private = "file")
nearest_target :: proc() -> (string, bool) {
	best := -1
	best_d2: i64 = max(i64)
	for m, i in s.marks[:s.mark_count] {
		if m.kind != MARK_SCHOOL do continue // bags e coroas também são marcas
		dx, dy := i64(m.x - s.x), i64(m.y - s.y) // em 64 bits: longe, dx² + dy² passa de 32
		if d2 := dx * dx + dy * dy; d2 < best_d2 {best, best_d2 = i, d2}
	}
	if best < 0 do return "", false
	m := s.marks[best]
	dir, dist := compass(m.x, m.y)
	return fmt.tprintf("Cardume de %s: %d %s", species_name(int(m.species)), dist, dir), true
}

// Para que lado e a quantas células fica (x, y), olhando do barco.
compass :: proc(x, y: i32) -> (dir: string, dist: int) {
	DIRS := [8]string{"L", "SE", "S", "SO", "O", "NO", "N", "NE"}
	dx, dy := f32(x - s.x), f32(y - s.y)
	angle := math.atan2(dy, dx)
	return DIRS[(int(math.round(angle / (math.PI / 4))) + 8) % 8], int(math.sqrt(dx * dx + dy * dy))
}

world_name :: proc(kind: u8) -> string {
	switch kind {
	case WORLD_STORM: return "Tempestade"
	case WORLD_SQUID: return "Maré de lulas"
	case WORLD_GHOST: return "Navio fantasma"
	}
	return "?"
}

world_color :: proc(kind: u8) -> rl.Color {
	switch kind {
	case WORLD_STORM: return {170, 190, 225, 255}
	case WORLD_SQUID: return SPECIES[8].color // lula-gigante
	case WORLD_GHOST: return COLOR_GHOST
	}
	return COLOR_QUIET
}

boss_name :: proc(kind: u8) -> string {
	switch kind {
	case BOSS_MEGALODON: return "Megalodon"
	case BOSS_KRAKEN: return "Kraken"
	case BOSS_CTHULHU: return "Cthulhu"
	}
	return "?"
}

boss_color :: proc(kind: u8) -> rl.Color {
	switch kind {
	case BOSS_MEGALODON: return COLOR_MEGALODON
	case BOSS_KRAKEN: return COLOR_KRAKEN
	case BOSS_CTHULHU: return COLOR_CTHULHU
	}
	return COLOR_QUIET
}

// --- painel ------------------------------------------------------------------------

draw_hud :: proc() {
	sw, sh := f32(rl.GetScreenWidth()), f32(rl.GetScreenHeight())
	px := sw - PANEL_W
	rl.DrawRectangleV({px, 0}, {PANEL_W, sh}, COLOR_PANEL)
	x := px + 14
	y: f32 = 12

	text("CANANEIA DEEP SEA", x, y, 20, COLOR_ACCENT)
	y += 30
	text(s.players[s.my_id].name, x, y, 20, COLOR_INK)
	money := money_text(s.money)
	text(money, sw - 14 - text_width(money, 20), y, 20, COLOR_ACCENT)
	y += 24
	text(fmt.tprintf("Porão %d/%d", hold_count(), s.capacity), x, y, 20, COLOR_INK)
	online := fmt.tprintf("%d online", s.online) if !s.offline else "offline"
	text(online, sw - 14 - text_width(online, 20), y, 20, COLOR_QUIET)
	y += 24

	// Vida do barco: verde, amarela abaixo da metade, vermelha no fim.
	life := "AVARIADO" if s.broken else fmt.tprintf("Vida %d/%d", s.hp, s.hp_max)
	text(life, x, y, 20, COLOR_INK)
	vel := fmt.tprintf("Vel %.1f/%d", f32(s.speed_q) / 16, s.speed)
	text(vel, sw - 14 - text_width(vel, 20), y, 20, COLOR_QUIET)
	y += 22
	frac := f32(s.hp) / f32(max(s.hp_max, 1))
	bar_w: f32 = PANEL_W - 28
	bar_color := rl.Color{128, 237, 153, 255} if frac > 0.5 else (COLOR_ACCENT if frac > 0.25 else rl.Color{255, 107, 107, 255})
	rl.DrawRectangleV({x, y}, {bar_w, 8}, {40, 50, 66, 255})
	rl.DrawRectangleV({x, y}, {bar_w * frac, 8}, bar_color)
	y += 14

	// Arma: pronta ou recarregando. Na zona segura, o aviso no lugar.
	if s.safe {
		text("Zona segura: ninguém atira aqui", x, y, 10, {128, 237, 153, 255})
	} else if _, base, armed := equipped_weapon(); armed {
		state := "pronta" if s.reload == 0 else "recarregando..."
		text(fmt.tprintf("%s: %s", item_name(base), state), x, y, 10, COLOR_INK if s.reload == 0 else COLOR_QUIET)
	} else {
		text("Sem arma: equipe uma no inventário (I)", x, y, 10, COLOR_QUIET)
	}
	y += 16
	if s.has_mission {
		text(fmt.tprintf("Missão da sereia: afundar %s", mission_target()), x, y, 10, COLOR_MERMAID)
		y += 14
	}
	// Peixe que sobrou na região: pescar demais esvazia, e ele volta com o tempo.
	if !s.offline {
		stock := f32(s.stock_pct) / 100
		stock_color := COLOR_SCHOOL if s.stock_pct > 50 else (COLOR_ACCENT if s.stock_pct > 20 else rl.Color{255, 107, 107, 255})
		text(fmt.tprintf("Peixe na região: %d%%", s.stock_pct), x, y, 10, stock_color)
		rl.DrawRectangleV({x + 130, y + 3}, {bar_w - 130, 6}, {40, 50, 66, 255})
		rl.DrawRectangleV({x + 130, y + 3}, {(bar_w - 130) * stock, 6}, stock_color)
		y += 14
	}
	// Clima: chuva ou neblina, e quanto falta para mudar.
	if s.weather != WEATHER_CLEAR {
		secs := s.weather_secs
		effect := "pesca +25%" if s.weather == WEATHER_RAIN else fmt.tprintf("visão de %d células", FOG_VIEW)
		color := COLOR_SCHOOL if s.weather == WEATHER_RAIN else COLOR_INK
		text(fmt.tprintf("%s (%d:%02d): %s", weather_name(s.weather), secs / 60, secs % 60, effect), x, y, 10, color)
		y += 14
	}

	// Evento do mundo: o que é, quanto tempo falta e onde fica.
	if s.world.kind != WORLD_NONE {
		dir, dist := compass(s.world.x, s.world.y)
		place := "você está nela!" if dist <= int(s.world.radius) else fmt.tprintf("%d %s", dist, dir)
		secs := s.world.secs
		text(fmt.tprintf("%s (%d:%02d): %s", world_name(s.world.kind), secs / 60, secs % 60, place), x, y, 10, world_color(s.world.kind))
		y += 14
	}
	// Boss: quanto tempo falta para ele ir embora e onde está.
	if s.boss.kind != BOSS_NONE {
		dir, dist := compass(s.boss.x, s.boss.y)
		secs := s.boss.secs
		text(fmt.tprintf("Boss %s (%d:%02d): %d %s", boss_name(s.boss.kind), secs / 60, secs % 60, dist, dir), x, y, 10, boss_color(s.boss.kind))
		y += 14
	}
	// Botos por perto ajudando na pesca (ou fugindo, se você atirou num).
	if boto_near() {
		if rl.GetTime() < s.boto_grudge {
			text("Botos por perto, mas fogem de você", x, y, 10, COLOR_BOTO)
		} else {
			text("Botos ajudando na pesca: +50%", x, y, 10, COLOR_BOTO)
		}
		y += 14
	}
	// Favor: o que você aceitou (para onde ir) ou o seu pedido (como está).
	if line, ok := favor_hud_line(); ok {
		text(line, x, y, 10, COLOR_FAVOR)
		y += 14
	}

	map_view_follow(&s.minimap, MINIMAP_CELLS, 2)
	draw_map_at(&s.minimap, px + (PANEL_W - MINIMAP_SIZE) / 2, y, MINIMAP_SIZE)
	y += MINIMAP_SIZE + 6
	if target, ok := nearest_target(); ok {
		text(target, x, y, 10, COLOR_ACCENT)
		y += 14
	}
	if s.wp_follow > 0 {
		w := s.waypoints[s.wp_follow - 1]
		if w[0] != 0 || w[1] != 0 {
			dir, dist := compass(w[0], w[1])
			text(fmt.tprintf("Waypoint %d: %d %s", s.wp_follow, dist, dir), x, y, 10, COLOR_WAYPOINT)
			y += 14
		}
	}
	text("M amplia o mapa · N liga/desliga o som", x, y, 10, COLOR_QUIET)
	y += 22

	text("RANKING", x, y, 20, COLOR_QUIET)
	y += 24
	for e, i in s.rank[:s.rank_count] {
		if y > sh - 68 do break
		color := COLOR_ACCENT if e.name == s.players[s.my_id].name else (COLOR_INK if e.online else COLOR_QUIET)
		text(fmt.tprintf("%d. %s", i + 1, e.name), x, y, 20, color)
		m := money_text(e.money)
		text(m, sw - 14 - text_width(m, 20), y, 20, color)
		y += 22
	}
	text("Q quadro de favores  P pedir um favor", x, sh - 60, 10, COLOR_QUIET)
	text("B mercenário  C mecânico  E sereia (S, no mar)  F armeiro (A)", x, sh - 46, 10, COLOR_QUIET)
	text("Clique ou Espaço atira na mira (+)", x, sh - 32, 10, COLOR_QUIET)
	text("WASD/setas navega  E lojista  U estaleiro  I inventário  Esc fecha", x, sh - 18, 10, COLOR_QUIET)

	draw_log(px)
	draw_boss_bar(px)
	tip := ""
	if s.at_dock do tip = "No cais. E: lojista (L)  U: estaleiro (E)  B: mercenário (M)  C: mecânico (C)"
	if s.at_mermaid do tip = "A sereia (S) está ouvindo. E: falar com ela"
	if s.at_armory do tip = "Forte do armeiro. F: comprar armas"
	if fav, ok := village_fav(); ok && s.at_village {
		tip = fmt.tprintf("Vila de pescadores. E: lojista (paga +25%% por %s)  F: mascate (K)", species_name(fav))
	}
	// Ataques de boss que mudam o controle do barco: o aviso fica por cima de tudo.
	if s.grabbed do tip = "Preso! Um tentáculo segura o barco."
	if s.mad do tip = "Loucura! Perto do Cthulhu o leme está invertido."
	if tip != "" && !menu_open() {
		w := text_width(tip, 20)
		tx := (px - w) / 2
		rl.DrawRectangleV({tx - 10, 8}, {w + 20, 30}, {0, 0, 0, 170})
		text(tip, tx, 13, 20, COLOR_ACCENT)
	}

}

// Barra de vida do boss no alto da tela. A vida é uma só para todo mundo,
// então ela aparece mesmo para quem ainda está longe, indo ajudar.
@(private = "file")
draw_boss_bar :: proc(world_w: f32) {
	b := s.boss
	if b.kind == BOSS_NONE || menu_open() do return
	w := min(world_w - 40, 420)
	x := (world_w - w) / 2
	y: f32 = 46 // embaixo da dica do cais (8 a 38)
	color := boss_color(b.kind)
	frac := f32(b.hp) / f32(max(b.hp_max, 1))
	rl.DrawRectangleV({x - 8, y - 4}, {w + 16, 40}, {0, 0, 0, 170})
	title := fmt.tprintf("%s  %d/%d", boss_name(b.kind), b.hp, b.hp_max)
	text(title, x + (w - text_width(title, 20)) / 2, y, 20, color)
	rl.DrawRectangleV({x, y + 22}, {w, 8}, {40, 50, 66, 255})
	rl.DrawRectangleV({x, y + 22}, {w * frac, 8}, color)
}

// Diário de bordo no canto de baixo, sumindo com o tempo.
@(private = "file")
draw_log :: proc(world_w: f32) {
	sh := f32(rl.GetScreenHeight())
	now := rl.GetTime()
	y := sh - 10 - f32(s.log_count) * 22
	for line, i in s.log[:s.log_count] {
		age := now - line.time
		alpha := u8(255 * clamp(1 - (age - 8) / 4, 0.25, 1)) // depois de 8 s vai apagando
		w := text_width(line.text, 20)
		rl.DrawRectangleV({6, y - 2}, {min(w + 12, world_w - 12), 22}, {0, 0, 0, alpha / 2})
		color := COLOR_INK if i == s.log_count - 1 else COLOR_QUIET
		text(line.text, 12, y, 20, {color.r, color.g, color.b, alpha})
		y += 22
	}
}

// --- loja ----------------------------------------------------------------------------

draw_shop :: proc() {
	world_w := f32(rl.GetScreenWidth() - PANEL_W)
	w: f32 = 620
	rows := 0
	for h in s.hold do rows += 1 if h > 0 else 0
	fav, at_village := village_fav()
	at_village = at_village && s.at_village
	h := f32(170 + max(rows, 1) * 26 + (30 if at_village else 0))
	x := (world_w - w) / 2
	y := (f32(rl.GetScreenHeight()) - h) / 2
	rl.DrawRectangleV({x, y}, {w, h}, COLOR_PANEL)
	rl.DrawRectangleLinesEx({x, y, w, h}, 2, COLOR_ACCENT)

	cx := x + 20
	cy := y + 16
	if at_village {
		text("LOJISTA DA VILA", cx, cy, 20, COLOR_VILLAGE)
		cy += 26
		text(fmt.tprintf("\"Aqui %s vale 25%% a mais, marujo.\"", species_name(fav)), cx, cy, 20, COLOR_QUIET)
	} else {
		text("LOJISTA", cx, cy, 20, COLOR_ACCENT)
		cy += 26
		text("\"Peixe fresco? Pago o preço do dia, marujo.\"", cx, cy, 20, COLOR_QUIET)
	}
	cy += 36

	total: u32
	if rows == 0 {
		text("Porão vazio. Vá pescar!", cx, cy, 20, COLOR_INK)
		cy += 26
	}
	for n, i in s.hold {
		if n == 0 do continue
		price := u32(s.prices[i])
		if at_village && i == fav do price = price * 125 / 100 // mesma conta do servidor
		value := price * u32(n)
		total += value
		text(fmt.tprintf("[%d] %s", i + 1, species_name(i)), cx, cy, 20, SPECIES[i].color)
		text(fmt.tprintf("x%d", n), cx + 280, cy, 20, COLOR_INK)
		text(money_text(price), cx + 350, cy, 20, COLOR_VILLAGE if at_village && i == fav else COLOR_QUIET)
		v := money_text(value)
		text(v, x + w - 20 - text_width(v, 20), cy, 20, COLOR_INK)
		cy += 26
	}
	cy += 10
	text(fmt.tprintf("[T] Vender tudo por %s", money_text(total)), cx, cy, 20, COLOR_ACCENT)
	cy += 30
	// Na vila não tem estaleiro, mas o lojista conserta.
	if at_village {
		missing := s.hp_max - s.hp
		if missing > 0 {
			cost := money_text(u32(missing * REPAIR_CENTS_PER_HP))
			text(fmt.tprintf("[R] Consertar %d de vida por %s", missing, cost), cx, cy, 20, COLOR_ACCENT)
		} else {
			text("Casco inteiro, nada para consertar.", cx, cy, 20, COLOR_QUIET)
		}
		cy += 30
	}
	text("Número vende a espécie.  E ou Esc fecha.", cx, cy, 20, COLOR_QUIET)
}

// --- estaleiro --------------------------------------------------------------------

draw_shipyard :: proc() {
	world_w := f32(rl.GetScreenWidth() - PANEL_W)
	w: f32 = 700
	h: f32 = 330
	x := (world_w - w) / 2
	y := (f32(rl.GetScreenHeight()) - h) / 2
	rl.DrawRectangleV({x, y}, {w, h}, COLOR_PANEL)
	rl.DrawRectangleLinesEx({x, y, w, h}, 2, COLOR_ACCENT)

	cx := x + 20
	cy := y + 16
	text("ESTALEIRO", cx, cy, 20, COLOR_ACCENT)
	cy += 26
	text("\"Barco bom é barco cuidado. O que vai ser hoje?\"", cx, cy, 20, COLOR_QUIET)
	cy += 40

	// Cada peça: nível agora, efeito agora -> efeito do próximo nível e o preço.
	for part in 0 ..< PART_COUNT {
		lv := s.boat_level[part]
		text(fmt.tprintf("[%d] %s  nível %d", part + 1, PART_NAMES[part], lv + 1), cx, cy, 20, COLOR_INK)
		if lv + 1 < BOAT_LEVELS {
			price := UPGRADE_PRICE[lv + 1]
			price_text := money_text(price)
			text(price_text, x + w - 20 - text_width(price_text, 20), cy, 20, COLOR_ACCENT if s.money >= price else COLOR_QUIET)
			text(fmt.tprintf("%s  ->  %s", part_effect(part, lv), part_effect(part, lv + 1)), cx + 36, cy + 24, 20, COLOR_QUIET)
		} else {
			text("máximo", x + w - 20 - text_width("máximo", 20), cy, 20, COLOR_QUIET)
			text(part_effect(part, lv), cx + 36, cy + 24, 20, COLOR_QUIET)
		}
		cy += 56
	}

	cy += 6
	missing := s.hp_max - s.hp
	if missing > 0 {
		cost := money_text(u32(missing * REPAIR_CENTS_PER_HP))
		text(fmt.tprintf("[R] Consertar %d de vida por %s", missing, cost), cx, cy, 20, COLOR_ACCENT)
	} else {
		text("Casco inteiro, nada para consertar.", cx, cy, 20, COLOR_QUIET)
	}
	cy += 34
	text("Número compra o próximo nível.  U ou Esc fecha.", cx, cy, 20, COLOR_QUIET)
}

// --- armeiro ---------------------------------------------------------------------

draw_armory :: proc() {
	world_w := f32(rl.GetScreenWidth() - PANEL_W)
	w: f32 = 680
	h: f32 = 170 + ARMORY_OFFERS * 30
	x := (world_w - w) / 2
	y := (f32(rl.GetScreenHeight()) - h) / 2
	rl.DrawRectangleV({x, y}, {w, h}, COLOR_PANEL)
	rl.DrawRectangleLinesEx({x, y, w, h}, 2, COLOR_ARMORY)

	cx := x + 20
	cy := y + 16
	text("ARMEIRO", cx, cy, 20, COLOR_ARMORY)
	cy += 26
	text("\"Arma nova, de fábrica. A raridade eu garanto, o resto é sorte.\"", cx, cy, 20, COLOR_QUIET)
	cy += 36

	// Cada oferta: nome e raridade, alcance e recarga da arma, e o preço.
	for o, i in ARMORY {
		text(fmt.tprintf("[%d] %s (%s)", i + 1, item_name(o.base), rarity_name(o.rarity)), cx, cy, 20, rarity_color(o.rarity))
		if wp, ok := weapon_of(o.base); ok {
			text(fmt.tprintf("alcance %d  recarga %.1f s", wp.range, f32(wp.reload) / 10), cx + 300, cy, 20, COLOR_QUIET)
		}
		price := money_text(o.price)
		text(price, x + w - 20 - text_width(price, 20), cy, 20, COLOR_ACCENT if s.money >= o.price else COLOR_QUIET)
		cy += 30
	}
	cy += 10
	text("Número compra. A arma vai para a bolsa (I para equipar).", cx, cy, 20, COLOR_INK)
	cy += 30
	text("F ou Esc fecha.", cx, cy, 20, COLOR_QUIET)
}

// --- mascate ---------------------------------------------------------------------

draw_peddler :: proc() {
	world_w := f32(rl.GetScreenWidth() - PANEL_W)
	w: f32 = 720
	h: f32 = 430
	x := (world_w - w) / 2
	y := (f32(rl.GetScreenHeight()) - h) / 2
	rl.DrawRectangleV({x, y}, {w, h}, COLOR_PANEL)
	rl.DrawRectangleLinesEx({x, y, w, h}, 2, COLOR_PEDDLER)

	cx := x + 20
	cy := y + 16
	c := &s.catalog
	text("MASCATE", cx, cy, 20, COLOR_PEDDLER)
	if c.ok {
		// Contagem até a troca do catálogo, no canto.
		left := fmt.tprintf("troca em %d:%02d", c.secs / 60, c.secs % 60)
		text(left, x + w - 20 - text_width(left, 20), cy, 20, COLOR_QUIET)
	}
	cy += 26
	text("\"Coisa fina, de longe. Só tenho um de cada, hein?\"", cx, cy, 20, COLOR_QUIET)
	cy += 36
	if !c.ok {
		text("Abrindo a banca...", cx, cy, 20, COLOR_INK)
		return
	}

	// Os itens à venda: nome, encanto e raridade, os stats e o preço.
	for o, i in c.offers {
		it := o.item
		if it.base == ITEM_NONE {
			text(fmt.tprintf("[%d] vendido", i + 1), cx, cy, 20, COLOR_QUIET)
			cy += 62
			continue
		}
		text(fmt.tprintf("[%d] %s +%d (%s)", i + 1, item_name(it.base), it.enchant, rarity_name(it.rarity)), cx, cy, 20, item_color(it))
		price := money_text(o.price)
		text(price, x + w - 20 - text_width(price, 20), cy, 20, COLOR_ACCENT if s.money >= o.price else COLOR_QUIET)
		sx := cx + 36
		for v, st in it.stats {
			if v == 0 do continue
			stat := fmt.tprintf("%+d%s %s", v, STAT_UNITS[st], STAT_NAMES[st])
			text(stat, sx, cy + 26, 20, COLOR_INK)
			sx += text_width(stat, 20) + 20
		}
		cy += 62
	}

	// A encomenda. O pagamento é estimado pelo preço de agora: na entrega, vale o do momento.
	cy += 6
	text("ENCOMENDA", cx, cy, 20, COLOR_PEDDLER)
	cy += 28
	sp := c.quest_species
	text(fmt.tprintf("%d %s", c.quest_count, species_name(sp)), cx, cy, 20, SPECIES[sp].color if sp < FISH_COUNT else COLOR_INK)
	have := s.hold[sp] if sp < FISH_COUNT else 0
	text(fmt.tprintf("no porão: %d", have), cx + 260, cy, 20, COLOR_INK if have >= c.quest_count else COLOR_QUIET)
	cy += 28
	if c.quest_done {
		text("Você já entregou esta. Volte na próxima troca.", cx, cy, 20, COLOR_QUIET)
	} else {
		pay := u32(s.prices[sp] if sp < FISH_COUNT else 0) * u32(c.quest_count) * 2
		color := COLOR_ACCENT if have >= c.quest_count else COLOR_QUIET
		text(fmt.tprintf("[G] Entregar: uns %s agora, mais um baú", money_text(pay)), cx, cy, 20, color)
	}
	text("Número compra.  F ou Esc fecha.", cx, y + h - 30, 20, COLOR_QUIET)
}

// --- mercenário -----------------------------------------------------------------

draw_mercenary :: proc() {
	world_w := f32(rl.GetScreenWidth() - PANEL_W)
	w: f32 = 680
	h: f32 = 180 + LOOT_SLOTS * 26
	x := (world_w - w) / 2
	y := (f32(rl.GetScreenHeight()) - h) / 2
	rl.DrawRectangleV({x, y}, {w, h}, COLOR_PANEL)
	rl.DrawRectangleLinesEx({x, y, w, h}, 2, COLOR_ACCENT)

	cx := x + 20
	cy := y + 16
	text("MERCENÁRIO", cx, cy, 20, COLOR_ACCENT)
	cy += 26
	text("\"Bag dos outros? Eu fico com ela, os peixes ficam com você.\"", cx, cy, 20, COLOR_QUIET)
	cy += 40

	// O que o barco carrega. A coroa do alvo da sereia ele não pega.
	fish, crowns := 0, 0
	for &l in s.loot {
		switch l.kind {
		case LOOT_BAG:
			text(fmt.tprintf("$ Bag de %s", loot_owner(&l)), cx, cy, 20, COLOR_BAG)
			n := fmt.tprintf("%d peixes", l.fish)
			text(n, x + w - 20 - text_width(n, 20), cy, 20, COLOR_INK)
			fish += l.fish
		case LOOT_CROWN:
			if s.has_mission && loot_owner(&l) == mission_target() {
				text(fmt.tprintf("W Coroa de %s (essa é da sereia)", loot_owner(&l)), cx, cy, 20, COLOR_MERMAID)
			} else {
				text(fmt.tprintf("W Coroa de %s", loot_owner(&l)), cx, cy, 20, COLOR_ACCENT)
				bounty := money_text(CROWN_BOUNTY_CENTS)
				text(bounty, x + w - 20 - text_width(bounty, 20), cy, 20, COLOR_INK)
				crowns += 1
			}
		case:
			continue
		}
		cy += 26
	}
	if fish == 0 && crowns == 0 do text("Nada para entregar. Afunde alguém e pegue a bag!", cx, cy, 20, COLOR_QUIET)

	// Os peixes vão para o porão: só cabe o que tem de espaço.
	room := max(s.capacity - hold_count(), 0)
	cy = y + h - 64
	deal := fmt.tprintf("[T] Entregar: %d peixe(s) para o porão e %s", min(fish, room), money_text(u32(crowns) * CROWN_BOUNTY_CENTS))
	text(deal, cx, cy, 20, COLOR_ACCENT if fish > 0 || crowns > 0 else COLOR_QUIET)
	cy += 30
	text("T entrega.  B ou Esc fecha.", cx, cy, 20, COLOR_QUIET)
}

// --- sereia -------------------------------------------------------------------------

draw_mermaid :: proc() {
	world_w := f32(rl.GetScreenWidth() - PANEL_W)
	w: f32 = 700
	h: f32 = 260
	x := (world_w - w) / 2
	y := (f32(rl.GetScreenHeight()) - h) / 2
	rl.DrawRectangleV({x, y}, {w, h}, COLOR_PANEL)
	rl.DrawRectangleLinesEx({x, y, w, h}, 2, COLOR_MERMAID)

	cx := x + 20
	cy := y + 16
	text("SEREIA", cx, cy, 20, COLOR_MERMAID)
	cy += 26
	if !s.has_mission {
		text("\"Gire a roleta, marujo. A sorte é do mar...\"", cx, cy, 20, COLOR_QUIET)
		cy += 40
		text("40%  ela rouba 10% do seu dinheiro (no máximo $100)", cx, cy, 20, COLOR_INK)
		cy += 26
		text("45%  missão: afundar um capitão e trazer a coroa dele", cx, cy, 20, COLOR_INK)
		cy += 26
		text("15%  ela só canta", cx, cy, 20, COLOR_INK)
		cy += 40
		text("[G] Girar a roleta (uma vez por minuto)", cx, cy, 20, COLOR_MERMAID)
	} else {
		target := mission_target()
		text(fmt.tprintf("\"Afunde %s e me traga a coroa. Eu encanto um item seu.\"", target), cx, cy, 20, COLOR_QUIET)
		cy += 40
		has_crown := false
		for &l in s.loot {
			if l.kind == LOOT_CROWN && loot_owner(&l) == target do has_crown = true
		}
		if has_crown {
			text(fmt.tprintf("[G] Entregar a coroa de %s", target), cx, cy, 20, COLOR_MERMAID)
			cy += 26
			text("Ela encanta um item aleatório da bolsa (até +3).", cx, cy, 20, COLOR_QUIET)
		} else {
			text(fmt.tprintf("Você ainda não tem a coroa de %s.", target), cx, cy, 20, COLOR_INK)
			cy += 26
			text("Afunde o barco e passe por cima da coroa (W) no mar.", cx, cy, 20, COLOR_QUIET)
		}
		cy += 40
		text("[X] Desistir da missão", cx, cy, 20, COLOR_QUIET)
	}
	text("E ou Esc fecha.", cx, y + h - 30, 20, COLOR_QUIET)
}

// --- mecânico ------------------------------------------------------------------

draw_mechanic :: proc() {
	world_w := f32(rl.GetScreenWidth() - PANEL_W)
	w: f32 = 640
	h: f32 = 170 + BAG_SIZE * 26
	x := (world_w - w) / 2
	y := (f32(rl.GetScreenHeight()) - h) / 2
	rl.DrawRectangleV({x, y}, {w, h}, COLOR_PANEL)
	rl.DrawRectangleLinesEx({x, y, w, h}, 2, COLOR_ACCENT)

	cx := x + 20
	cy := y + 16
	text("MECÂNICO", cx, cy, 20, COLOR_ACCENT)
	cy += 26
	text("\"Dois iguais viram um melhor. Pode confiar.\"", cx, cy, 20, COLOR_QUIET)
	cy += 36

	// A bolsa. > = o primeiro item escolhido.
	for it, i in s.bag {
		if i == s.mech_cursor do rl.DrawRectangleV({cx - 8, cy - 3}, {w - 24, 26}, {255, 255, 255, 28})
		if it.base == ITEM_NONE {
			text(fmt.tprintf("%2d   -", i + 1), cx, cy, 20, COLOR_QUIET)
		} else {
			mark := ">" if s.mech_first == i + 1 else " "
			ench := fmt.tprintf(" +%d", it.enchant) if it.enchant > 0 else ""
			text(fmt.tprintf("%2d %s %s%s (%s)", i + 1, mark, item_name(it.base), ench, rarity_name(it.rarity)), cx, cy, 20, rarity_color(it.rarity))
		}
		cy += 26
	}

	// O que sai se juntar o marcado com o que está no cursor.
	cy += 8
	if s.mech_first == 0 {
		text("Enter marca o primeiro item.", cx, cy, 20, COLOR_INK)
	} else {
		a, b := s.bag[s.mech_first - 1], s.bag[s.mech_cursor]
		if s.mech_first == s.mech_cursor + 1 || b.base == ITEM_NONE {
			text(fmt.tprintf("Escolha outro %s para juntar.", item_name(a.base)), cx, cy, 20, COLOR_INK)
		} else if a.base != b.base {
			text("Os dois precisam ser do mesmo tipo.", cx, cy, 20, {255, 140, 120, 255})
		} else {
			r := combine_rarity(a, b)
			price := COMBINE_PRICE[r]
			color := COLOR_ACCENT if s.money >= price else COLOR_QUIET
			text(fmt.tprintf("[Enter] Juntar: sai %s ou melhor, por %s", rarity_name(r), money_text(price)), cx, cy, 20, color)
		}
	}
	text("W/S escolhe  Enter marca/junta  C ou Esc fecha", cx, y + h - 30, 20, COLOR_QUIET)
}

// --- inventário -----------------------------------------------------------------

draw_inventory :: proc() {
	world_w := f32(rl.GetScreenWidth() - PANEL_W)
	w: f32 = 760
	h: f32 = 100 + BAG_SIZE * 26 + 36 + LOOT_SLOTS * 24
	x := (world_w - w) / 2
	y := (f32(rl.GetScreenHeight()) - h) / 2
	rl.DrawRectangleV({x, y}, {w, h}, COLOR_PANEL)
	rl.DrawRectangleLinesEx({x, y, w, h}, 2, COLOR_ACCENT)

	cx := x + 20
	text("INVENTÁRIO", cx, y + 16, 20, COLOR_ACCENT)

	// Lista da bolsa à esquerda. * = equipado.
	list_w: f32 = 400
	row_y := y + 52
	for it, i in s.bag {
		if i == s.inv_cursor do rl.DrawRectangleV({cx - 8, row_y - 3}, {list_w, 26}, {255, 255, 255, 28})
		if it.base == ITEM_NONE {
			text(fmt.tprintf("%2d   -", i + 1), cx, row_y, 20, COLOR_QUIET)
		} else {
			mark := "*" if it.equipped != 0 else " "
			ench := fmt.tprintf(" +%d", it.enchant) if it.enchant > 0 else ""
			text(fmt.tprintf("%2d %s %s%s", i + 1, mark, item_name(it.base), ench), cx, row_y, 20, item_color(it))
			if it.equipped != 0 {
				slot := EQUIP_NAMES[it.equipped] if int(it.equipped) < len(EQUIP_NAMES) else "?"
				text(slot, cx + list_w - 20 - text_width(slot, 20), row_y, 20, COLOR_ACCENT)
			}
		}
		row_y += 26
	}

	// Saque que o barco carrega (bags e coroas pegas no mar) e o placar.
	row_y += 10
	text("SAQUE", cx, row_y, 20, COLOR_QUIET)
	score := fmt.tprintf("abates %d  mortes %d", s.kills, s.deaths)
	text(score, cx + list_w - 20 - text_width(score, 20), row_y, 20, COLOR_QUIET)
	row_y += 26
	empty := true
	for &l in s.loot {
		switch l.kind {
		case LOOT_BAG: text(fmt.tprintf("$ Bag de %s (%d peixes)", loot_owner(&l), l.fish), cx, row_y, 20, COLOR_BAG)
		case LOOT_CROWN:
			// A coroa que a sereia pediu fica rosa.
			mission := s.has_mission && loot_owner(&l) == mission_target()
			text(fmt.tprintf("W Coroa de %s", loot_owner(&l)), cx, row_y, 20, COLOR_MERMAID if mission else COLOR_ACCENT)
		case: continue
		}
		empty = false
		row_y += 24
	}
	if empty do text("Nada por enquanto.", cx, row_y, 20, COLOR_QUIET)

	// Detalhes do item escolhido à direita.
	dx := cx + list_w + 20
	dy := y + 52
	sel := s.bag[s.inv_cursor]
	if sel.base == ITEM_NONE {
		text("Slot vazio", dx, dy, 20, COLOR_QUIET)
	} else {
		text(item_name(sel.base), dx, dy, 20, item_color(sel))
		dy += 24
		rarity := "arma única de boss" if item_is_unique(sel.base) else rarity_name(sel.rarity)
		text(rarity, dx, dy, 20, item_color(sel))
		// Arma: alcance e recarga, e o poder especial nas únicas.
		if wp, ok := weapon_of(sel.base); ok {
			dy += 24
			text(fmt.tprintf("Alcance %d  recarga %.1f s", wp.range, f32(wp.reload) / 10), dx, dy, 20, COLOR_QUIET)
			if wp.fx != FX_NONE {
				dy += 24
				text(fx_text(wp.fx), dx, dy, 10, COLOR_UNIQUE)
			}
		}
		if sel.enchant > 0 {
			dy += 24
			text(fmt.tprintf("Encanto da sereia +%d", sel.enchant), dx, dy, 20, COLOR_MERMAID)
		}
		dy += 32
		for v, st in sel.stats {
			if v == 0 do continue
			text(fmt.tprintf("%+d%s %s", v, STAT_UNITS[st], STAT_NAMES[st]), dx, dy, 20, COLOR_INK)
			dy += 24
		}
		for a in sel.affix {
			if a == AFFIX_NONE do continue
			text(fmt.tprintf("[%s]", affix_name(a)), dx, dy, 20, COLOR_QUIET)
			dy += 24
		}
	}

	// Total do barco embaixo, à direita.
	dy = y + h - 44 - STAT_COUNT * 24 - 28
	text("SEU BARCO", dx, dy, 20, COLOR_QUIET)
	dy += 28
	for v, st in s.stats {
		text(fmt.tprintf("%s: %d%s", STAT_NAMES[st], v, STAT_UNITS[st]), dx, dy, 20, COLOR_INK)
		dy += 24
	}

	if s.discard_armed {
		text("Aperte X de novo para jogar fora. Não tem volta!", cx, y + h - 30, 20, {255, 140, 120, 255})
	} else {
		text("W/S escolhe  Enter equipa/tira  X joga fora  I fecha", cx, y + h - 30, 20, COLOR_QUIET)
	}
}

draw_big_map :: proc() {
	sw, sh := f32(rl.GetScreenWidth()), f32(rl.GetScreenHeight())
	rl.DrawRectangleV({0, 0}, {sw, sh}, {0, 0, 0, 160})
	map_view_follow(&s.bigmap, BIGMAP_CELLS, 4)
	side := f32(BIGMAP_CELLS / 4)
	size := math.floor(min(sw, sh) * 0.86 / side * 4) / 4 * side // múltiplo de 1/4 para os pixels ficarem iguais
	x, y := (sw - size) / 2, (sh - size) / 2
	draw_map_at(&s.bigmap, x, y, size)
	s.bigmap_rect = {x, y, size, size}
	rl.DrawRectangleLinesEx({x - 2, y - 2, size + 4, size + 4}, 2, COLOR_ACCENT)
	text("Mapa do oceano  -  M ou Esc fecha", x, y - 26, 20, COLOR_ACCENT)
	text("Clique marca ou apaga um waypoint (até 8)  ·  1 a 8 escolhe qual seguir", x, y + size + 8, 10, COLOR_QUIET)
}

// Clique no mapa grande: em cima de um waypoint (até 6 pixels), apaga; num
// lugar vazio, marca um novo no primeiro número livre e já passa a seguir ele.
// Quem guarda é o servidor, que responde com o S_WAYPOINTS.
click_big_map :: proc() {
	r := s.bigmap_rect
	m := rl.GetMousePosition()
	if r.width <= 0 || !rl.CheckCollisionPointRec(m, r) do return
	k := r.width / f32(BIGMAP_CELLS)
	cx := s.x - BIGMAP_CELLS / 2 + i32((m.x - r.x) / k)
	cy := s.y - BIGMAP_CELLS / 2 + i32((m.y - r.y) / k)
	free := -1
	for w, i in s.waypoints {
		if w[0] == 0 && w[1] == 0 {
			if free < 0 do free = i
			continue
		}
		if abs(f32(w[0] - cx) * k) <= 6 && abs(f32(w[1] - cy) * k) <= 6 {
			send_waypoint(u8(i), 0, 0)
			if s.wp_follow == i + 1 do s.wp_follow = 0
			return
		}
	}
	if free < 0 {
		add_log("Já tem 8 waypoints. Clique em um deles no mapa para apagar.")
		return
	}
	if cx <= 0 || cy <= 0 || cx >= MAP_W || cy >= MAP_H do return
	send_waypoint(u8(free), cx, cy)
	s.wp_follow = free + 1
}

// --- tela de entrada ---------------------------------------------------------------

LOGO := [?]string {
	`        |\`,
	`        | \         C A N A N E I A`,
	`        |__\          D E E P   S E A`,
	`     ___|___\___`,
	`~~~~ \_________/ ~~~~~~~~~~~~~~~~~~~~~~~~~~`,
}

@(private = "file")
draw_input :: proc(label, value: string, x, y: f32, focused: bool) -> f32 {
	text(label, x, y, 20, COLOR_QUIET)
	box_y := y + 28
	rl.DrawRectangleV({x, box_y}, {340, 34}, COLOR_PANEL)
	rl.DrawRectangleLinesEx({x, box_y, 340, 34}, 2, COLOR_ACCENT if focused else COLOR_QUIET)
	text(value, x + 10, box_y + 7, 20, COLOR_INK)
	if focused && int(rl.GetTime() * 2) % 2 == 0 {
		cx := x + 12 + text_width(value, 20)
		rl.DrawRectangleV({cx, box_y + 7}, {10, 20}, COLOR_ACCENT)
	}
	return box_y + 48
}

draw_join :: proc() {
	sw, sh := rl.GetScreenWidth(), rl.GetScreenHeight()
	cols := sw / CELL_W
	top := sh / CELL_H / 2 - 7
	left := (cols - 44) / 2
	for line, row in LOGO {
		for ch, col in line {
			color := TILE_STYLE[.Water].fg if ch == '~' else COLOR_ACCENT
			glyph(left + i32(col), top + i32(row), ch, color)
		}
	}

	y := f32((top + 7) * CELL_H)
	bx := f32(sw) / 2 - 170
	y = draw_input("Nome do capitão:", string(s.name_buf[:s.name_len]), bx, y, !s.typing_pass)
	if s.url != "" {
		stars := strings.repeat("*", s.pass_len, context.temp_allocator)
		y = draw_input("Senha (nome novo cria a conta):", stars, bx, y, s.typing_pass)
		text("Enter para zarpar  -  Tab troca de campo", bx, y, 20, COLOR_ACCENT)
	} else {
		text("Enter para zarpar", bx, y, 20, COLOR_ACCENT)
	}
	y += 34
	if s.join_message != "" do text(s.join_message, bx, y, 20, {255, 140, 120, 255})

	server := fmt.tprintf("Servidor: %s", s.url) if s.url != "" else "Sem servidor (versão desktop): modo offline"
	text(server, 12, f32(sh) - 22, 10, COLOR_QUIET)
}

// Tem boto a até BOTO_HELP células do barco?
@(private = "file")
boto_near :: proc() -> bool {
	for p in s.predators[:s.pred_count] {
		if p.kind == PRED_BOTO && abs(p.x - s.x) <= BOTO_HELP && abs(p.y - s.y) <= BOTO_HELP do return true
	}
	return false
}
