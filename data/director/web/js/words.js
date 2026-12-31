// Os textos da interface. O idioma vem do projeto (language).
const WORDS = {
	"pt": {
		"go": "Vá até %s", "go_who": "Encontre %s", "spot": "o local marcado", "talk": "Fale com %s", "get": "Pegue %s", "get_many": "Pegue %s (%d de %d)", "deliver": "Entregue %s para %s",
		"drive": "Leve %s até %s", "drive_in": "Entre em %s", "defeat": "Vença %s (%d de %d)", "escape": "Fuja de %s", "survive": "Resista por %d segundos", "choose": "Decida",
		"e_talk": "[E] Falar com %s", "e_mission": "[E] %s", "e_enter": "[E] Entrar: %s", "e_leave": "[E] Sair para %s", "e_car": "[E] Dirigir %s", "e_out": "[E] Sair do veículo", "e_mount": "[E] Montar: %s", "e_dismount": "[E] Desmontar", "mount_on": "Monte em %s", "e_take": "[E] Pegar %s",
		"new": "Novo jogo", "continue": "Continuar", "resume": "Voltar ao jogo", "save": "Salvar", "saved": "Jogo salvo", "again": "Recomeçar a missão", "quit": "Sair", "done": "Missão cumprida: %s", "failed": "Missão falhou: %s",
		"down": "você caiu", "fell": "você saiu do mundo", "late": "o tempo acabou", "money": "$ %d", "gained": "Recebeu: %s", "weapon": "Arma: %s", "the_end": "Fim", "ended": "A história terminou. O lugar continua aberto.",
		"keys": "W A S D|andar\nMouse|olhar\nShift|correr\nEspaço|pular\nC|agachar\nE|falar, pegar, abrir, dirigir\nBotão esquerdo|atacar; de novo, emenda o golpe\nQ|golpe forte\nBotão direito (segurar)|defender; com arco, mirar\nAlt|esquivar; correndo, rolar\nAlt + A ou D|rolar para o lado\nTab|sacar, trocar e guardar a arma\nG|arremessar faca ou lança\nM|mapa\nEsc|este menu", "commands": "Comandos", "north": "N",
		"tip_melee": "%s na mão\n[Botão esquerdo] atacar   [Q] golpe forte   [Botão direito] defender\n[Alt] esquivar   [Tab] guardar ou sacar", "tip_ranged": "%s na mão\nSegure [Botão direito] para mirar   [Botão esquerdo] atirar\n[Alt] esquivar   [Tab] guardar ou sacar", "metres": "%d m", "loading": "Carregando", "serve": "Este jogo precisa do seu servidor: katana game run <pasta>",
	},
	"en": {
		"go": "Go to %s", "go_who": "Find %s", "spot": "the marked spot", "talk": "Talk to %s", "get": "Get %s", "get_many": "Get %s (%d of %d)", "deliver": "Deliver %s to %s",
		"drive": "Drive %s to %s", "drive_in": "Get in %s", "defeat": "Defeat %s (%d of %d)", "escape": "Escape from %s", "survive": "Hold out for %d seconds", "choose": "Decide",
		"e_talk": "[E] Talk to %s", "e_mission": "[E] %s", "e_enter": "[E] Enter: %s", "e_leave": "[E] Leave to %s", "e_car": "[E] Drive %s", "e_out": "[E] Leave the vehicle", "e_mount": "[E] Ride %s", "e_dismount": "[E] Dismount", "mount_on": "Ride %s", "e_take": "[E] Take %s",
		"new": "New game", "continue": "Continue", "resume": "Back to the game", "save": "Save", "saved": "Game saved", "again": "Restart the mission", "quit": "Quit", "done": "Mission complete: %s", "failed": "Mission failed: %s",
		"down": "you went down", "fell": "you left the world", "late": "time ran out", "money": "$ %d", "gained": "Received: %s", "weapon": "Weapon: %s", "the_end": "The end", "ended": "The story is over. The place is still open.",
		"keys": "W A S D|walk\nMouse|look\nShift|run\nSpace|jump\nC|crouch\nE|talk, take, open, drive\nLeft button|attack; again to chain hits\nQ|heavy hit\nRight button (hold)|block; with a bow, aim\nAlt|dodge; while running, roll\nAlt + A or D|roll to the side\nTab|draw, change and put away the weapon\nG|throw a knife or spear\nM|map\nEsc|this menu", "commands": "Controls", "north": "N",
		"tip_melee": "%s in hand\n[Left button] attack   [Q] heavy hit   [Right button] block\n[Alt] dodge   [Tab] put away or draw", "tip_ranged": "%s in hand\nHold [Right button] to aim   [Left button] shoot\n[Alt] dodge   [Tab] put away or draw", "metres": "%d m", "loading": "Loading", "serve": "This game needs its server: katana game run <folder>",
	},
};

const SPOTS = {      // os pontos que tem nome no mapa; os outros sao so alvos das missoes
	"pt": { "castle": "Castelo", "market": "Feira", "tavern": "Taverna", "smithy": "Ferraria", "church": "Igreja", "mill": "Moinho", "bridge": "Ponte", "drawbridge": "Ponte levadiça" },
	"en": { "castle": "Castle", "market": "Market", "tavern": "Tavern", "smithy": "Smithy", "church": "Church", "mill": "Mill", "bridge": "Bridge", "drawbridge": "Drawbridge" },
};

let lang = "en";
export const spotName = id => SPOTS[lang][id] || "";
export const speak = l => { lang = WORDS[l] ? l : "en"; };
export function say(key, ...args) { let i = 0; return WORDS[lang][key].replace(/%[sd]/g, () => args[i++]); }
