// De longe, as copias leves do modelo (<modelo>_lod1.glb...): que copia mostrar a cada distancia. Os numeros vem de data/rules.json ("far"), em tamanhos
// da coisa. As mesmas contas estao em scripts/far.gd (Godot) e js/far.js (navegador).
#pragma once
#include "KCore.h"

namespace kg {
struct Far {
	std::vector<double> at;      // ate que distancia vale cada nivel, em metros; vazio = so o modelo inteiro
	double back = 1;
	int now = 0;      // 0 = o modelo inteiro
	void setup(const Json& rules, double size, size_t copies) {
		at.clear(); now = 0; back = rules["back"].num(1);
		if (rules["on"].num() > 0) for (size_t i = 0; i < copies && i < rules["at"].size(); i++) at.push_back(rules["at"].at(i).num() * size);
	}
	int look(double d) {
		while (now < static_cast<int>(at.size()) && d > at[static_cast<size_t>(now)]) now++;
		while (now > 0 && d < at[static_cast<size_t>(now) - 1] * back) now--;      // volta um pouco antes: na beira, nao fica trocando
		return now;
	}
};
}
