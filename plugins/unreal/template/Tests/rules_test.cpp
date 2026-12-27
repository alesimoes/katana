// Tests of the rules, without the engine: g++ -std=c++17 Tests/rules_test.cpp && ./a.out
#include "../Source/@@NAME@@/Rules.h"
#include <cstdio>

static int Failed = 0;

static void Check(const char* Name, bool Passed)
{
	if (!Passed)
	{
		++Failed;
		std::printf("FAIL %s\n", Name);
	}
}

int main()
{
	Rules::Game A(7), B(7);
	for (int I = 0; I < 300; ++I) { A.Advance(1, 0); B.Advance(1, 0); }
	Check("the same seed gives the same game", A.X == B.X && A.SparkX == B.SparkX && A.Light == B.Light);

	Rules::Game C(1);
	for (int I = 0; I < 600; ++I) C.Advance(-1, -1);
	Check("the player stays inside the field", C.X == Rules::PlayerRadius && C.Y == Rules::PlayerRadius);

	Rules::Game D(3);
	D.Light = 0.5f;
	D.SparkX = D.X;
	D.SparkY = D.Y;
	Check("a spark gives a point and light", D.Advance(0, 0) == Rules::Event::Spark && D.Score == 1 && D.Light > 0.7f);

	Rules::Game E(3);
	E.SparkX = E.SparkY = 30;
	for (int I = 0; I < 60 * 13; ++I) E.Advance(0, 0);
	Check("the game ends when the light is gone", E.Over);

	std::printf("%d failed\n", Failed);
	return Failed ? 1 : 0;
}
