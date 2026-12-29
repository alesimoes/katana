// Os textos da interface. O idioma vem do projeto (language).
const WORDS = {
	"pt": {
		"go": "Vá até %s", "go_who": "Encontre %s", "spot": "o local marcado", "talk": "Fale com %s", "get": "Pegue %s", "get_many": "Pegue %s (%d de %d)", "deliver": "Entregue %s para %s",
		"drive": "Leve %s até %s", "drive_in": "Entre em %s", "defeat": "Vença %s (%d de %d)", "escape": "Fuja de %s", "survive": "Resista por %d segundos", "choose": "Decida",
		"e_talk": "[E] Falar com %s", "e_mission": "[E] %s", "e_enter": "[E] Entrar: %s", "e_leave": "[E] Sair para %s", "e_car": "[E] Dirigir %s", "e_out": "[E] Sair do veículo", "e_take": "[E] Pegar %s",
		"new": "Novo jogo", "continue": "Continuar", "resume": "Voltar ao jogo", "again": "Recomeçar a missão", "quit": "Sair", "done": "Missão cumprida: %s", "failed": "Missão falhou: %s",
		"down": "você caiu", "fell": "você saiu do mundo", "late": "o tempo acabou", "money": "$ %d", "gained": "Recebeu: %s", "weapon": "Arma: %s", "the_end": "Fim", "ended": "A história terminou. A cidade continua aberta.",
		"keys": "WASD andar   Shift correr   Espaço pular   C agachar   E falar, pegar, dirigir   Esc menu\nMouse: esquerdo ataca, direito defende ou mira   Q golpe forte   Alt esquivar   Tab trocar de arma   G arremessar", "metres": "%d m", "loading": "Carregando", "serve": "Este jogo precisa do seu servidor: katana game run <pasta>",
	},
	"en": {
		"go": "Go to %s", "go_who": "Find %s", "spot": "the marked spot", "talk": "Talk to %s", "get": "Get %s", "get_many": "Get %s (%d of %d)", "deliver": "Deliver %s to %s",
		"drive": "Drive %s to %s", "drive_in": "Get in %s", "defeat": "Defeat %s (%d of %d)", "escape": "Escape from %s", "survive": "Hold out for %d seconds", "choose": "Decide",
		"e_talk": "[E] Talk to %s", "e_mission": "[E] %s", "e_enter": "[E] Enter: %s", "e_leave": "[E] Leave to %s", "e_car": "[E] Drive %s", "e_out": "[E] Leave the vehicle", "e_take": "[E] Take %s",
		"new": "New game", "continue": "Continue", "resume": "Back to the game", "again": "Restart the mission", "quit": "Quit", "done": "Mission complete: %s", "failed": "Mission failed: %s",
		"down": "you went down", "fell": "you left the world", "late": "time ran out", "money": "$ %d", "gained": "Received: %s", "weapon": "Weapon: %s", "the_end": "The end", "ended": "The story is over. The place is still open.",
		"keys": "WASD walk   Shift run   Space jump   C crouch   E talk, take, drive   Esc menu\nMouse: left attacks, right blocks or aims   Q heavy hit   Alt dodge   Tab change weapon   G throw", "metres": "%d m", "loading": "Loading", "serve": "This game needs its server: katana game run <folder>",
	},
};

let lang = "en";
export const speak = l => { lang = WORDS[l] ? l : "en"; };
export function say(key, ...args) { let i = 0; return WORDS[lang][key].replace(/%[sd]/g, () => args[i++]); }
