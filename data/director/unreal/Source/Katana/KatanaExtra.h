// Os pontos em que um jogo pode ter regras proprias. O corpo fica em KatanaExtra.cpp.
#pragma once
#include "Rules/KGame.h"

namespace KatanaExtra
{
	void Told(kg::Game& Game, const std::string& What, const std::string& Value);      // place, mission_started, step, choice, mission_done, mission_failed, ended
	void EachStep(kg::Game& Game, double Seconds);
}
