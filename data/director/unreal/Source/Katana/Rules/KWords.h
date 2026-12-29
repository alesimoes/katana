// Os textos da interface, em UTF-8. O idioma vem do projeto (language).
#pragma once
#include "KCore.h"

namespace kg {
struct Word { const char* key; const char* pt; const char* en; };
inline const Word* wordList() {
	static const Word W[] = {
		{"go", "Vá até %s", "Go to %s"},
		{"go_who", "Encontre %s", "Find %s"},
		{"spot", "o local marcado", "the marked spot"},
		{"talk", "Fale com %s", "Talk to %s"},
		{"get", "Pegue %s", "Get %s"},
		{"get_many", "Pegue %s (%d de %d)", "Get %s (%d of %d)"},
		{"deliver", "Entregue %s para %s", "Deliver %s to %s"},
		{"drive", "Leve %s até %s", "Drive %s to %s"},
		{"drive_in", "Entre em %s", "Get in %s"},
		{"defeat", "Vença %s (%d de %d)", "Defeat %s (%d of %d)"},
		{"escape", "Fuja de %s", "Escape from %s"},
		{"survive", "Resista por %d segundos", "Hold out for %d seconds"},
		{"choose", "Decida", "Decide"},
		{"e_talk", "[E] Falar com %s", "[E] Talk to %s"},
		{"e_mission", "[E] %s", "[E] %s"},
		{"e_enter", "[E] Entrar: %s", "[E] Enter: %s"},
		{"e_leave", "[E] Sair para %s", "[E] Leave to %s"},
		{"e_car", "[E] Dirigir %s", "[E] Drive %s"},
		{"e_out", "[E] Sair do veículo", "[E] Leave the vehicle"},
		{"e_take", "[E] Pegar %s", "[E] Take %s"},
		{"new", "Novo jogo", "New game"},
		{"continue", "Continuar", "Continue"},
		{"resume", "Voltar ao jogo", "Back to the game"},
		{"again", "Recomeçar a missão", "Restart the mission"},
		{"quit", "Sair", "Quit"},
		{"done", "Missão cumprida: %s", "Mission complete: %s"},
		{"failed", "Missão falhou: %s", "Mission failed: %s"},
		{"down", "você caiu", "you went down"},
		{"fell", "você saiu do mundo", "you left the world"},
		{"late", "o tempo acabou", "time ran out"},
		{"money", "$ %d", "$ %d"},
		{"gained", "Recebeu: %s", "Received: %s"},
		{"weapon", "Arma: %s", "Weapon: %s"},
		{"the_end", "Fim", "The end"},
		{"ended", "A história terminou. A cidade continua aberta.", "The story is over. The place is still open."},
		{"keys", "WASD andar   Shift correr   Espaço pular   C agachar   E falar, pegar, dirigir   Esc menu\nMouse: esquerdo ataca, direito defende ou mira   Q golpe forte   Alt esquivar   Tab trocar de arma   G arremessar", "WASD walk   Shift run   Space jump   C crouch   E talk, take, drive   Esc menu\nMouse: left attacks, right blocks or aims   Q heavy hit   Alt dodge   Tab change weapon   G throw"},
		{"metres", "%d m", "%d m"},
		{"loading", "Carregando", "Loading"},
		{nullptr, nullptr, nullptr}};
	return W;
}
inline std::string number(double v) { return std::to_string((long long)v); }
inline std::string say(bool pt, const char* key, const std::vector<std::string>& with = {}) {
	for (const Word* w = wordList(); w->key; w++) if (!std::strcmp(w->key, key)) {
		std::string o; size_t i = 0;
		for (const char* c = pt ? w->pt : w->en; *c; c++) if (*c == '%' && (c[1] == 's' || c[1] == 'd')) { if (i < with.size()) o += with[i++]; c++; } else o += *c;
		return o;
	}
	return key;
}
}      // namespace kg
