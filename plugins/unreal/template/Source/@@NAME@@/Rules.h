// Rules of the game in plain C++: no engine header, no clock. The same seed and the same input give the same game.
// Tests/rules_test.cpp runs them with the system compiler.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Rules
{
constexpr float Step = 1.0f / 60.0f;
constexpr float Width = 640.0f;
constexpr float Height = 400.0f;
constexpr float Speed = 220.0f;
constexpr float Fade = 0.08f;
constexpr float PlayerRadius = 14.0f;
constexpr float SparkRadius = 8.0f;

enum class Event { None, Spark, Over };

struct Game
{
	uint32_t Seed;
	float X = Width / 2, Y = Height / 2;
	float SparkX = 0, SparkY = 0;
	float Light = 1;
	int Score = 0;
	bool Over = false;

	explicit Game(uint32_t InSeed) : Seed(InSeed ? InSeed : 1) { PlaceSpark(); }

	// From 0 to 1 (xorshift).
	float Random()
	{
		Seed ^= Seed << 13;
		Seed ^= Seed >> 17;
		Seed ^= Seed << 5;
		return static_cast<float>(Seed >> 8) / 16777216.0f;
	}

	void PlaceSpark()
	{
		SparkX = 30 + Random() * (Width - 60);
		SparkY = 30 + Random() * (Height - 60);
	}

	// Advances one step. DX and DY go from -1 to 1.
	Event Advance(float DX, float DY)
	{
		if (Over) return Event::None;
		const float Length = std::max(1.0f, std::sqrt(DX * DX + DY * DY));
		X = std::min(Width - PlayerRadius, std::max(PlayerRadius, X + DX / Length * Speed * Step));
		Y = std::min(Height - PlayerRadius, std::max(PlayerRadius, Y + DY / Length * Speed * Step));
		Event Result = Event::None;
		if (std::hypot(X - SparkX, Y - SparkY) <= PlayerRadius + SparkRadius)
		{
			++Score;
			Light = std::min(1.0f, Light + 0.25f);
			PlaceSpark();
			Result = Event::Spark;
		}
		Light = std::max(0.0f, Light - Fade * Step);
		if (Light <= 0)
		{
			Over = true;
			Result = Event::Over;
		}
		return Result;
	}
};
}
