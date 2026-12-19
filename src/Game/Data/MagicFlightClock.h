#pragma once

#include "../../Resource/MagicTimingMode.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

struct MagicFlightStep
{
	double movementFrames = 0.0;
	bool expired = false;
};

struct MagicFlightClock
{
	// At the default game speed C++ travels 64 legacy movement steps per second.
	static constexpr double DefaultRate = 64.0 / 1000.0;
	MagicTimingMode mode = MagicTimingMode::FixedMilliseconds;
	double remainingMilliseconds = 0.0;
	double remainingMovementFrames = 0.0;

	static MagicFlightClock fromFrames(MagicTimingMode mode, double count, int imageInterval,
		double waitMilliseconds, double animationElapsed = 0.0, double stepRemainder = 0.0)
	{
		MagicFlightClock clock;
		clock.mode = mode;
		if (count <= 0.0 || mode == MagicTimingMode::FixedMilliseconds)
		{
			return clock;
		}
		const int interval = std::max(0, imageInterval);
		if (mode == MagicTimingMode::NativeAnimationFrames)
		{
			const double steps = nativeSteps(std::ceil(count), interval, animationElapsed, stepRemainder);
			clock.remainingMilliseconds = (steps - stepRemainder) / DefaultRate;
			// Native expiration precedes the final move.
			clock.remainingMovementFrames = steps - 1.0;
		}
		else if (mode == MagicTimingMode::CSharpAnimationFrames)
		{
			clock.remainingMilliseconds = durationAt60Hz(std::ceil(count), interval, waitMilliseconds, animationElapsed);
			clock.remainingMovementFrames = clock.remainingMilliseconds * DefaultRate;
		}
		else
		{
			clock.remainingMilliseconds = count / DefaultRate;
			clock.remainingMovementFrames = count;
		}
		return clock;
	}

	// Older C# saves can be between the final sprite update and the movement
	// which observes it. Resume on the same rounded 60 Hz schedule.
	static MagicFlightClock resumeCSharp(double count, int interval, double animationElapsed, double timeSinceCast)
	{
		const double update = std::round(timeSinceCast * 60.0 / 1000.0);
		const double time = std::round(update * 1000.0 / 60.0);
		if (count > 0.0)
		{
			return fromFrames(MagicTimingMode::CSharpAnimationFrames, count, interval, time, animationElapsed);
		}
		const double lastStep = std::round((update + 1.0) * 1000.0 / 60.0) - time;
		return { MagicTimingMode::CSharpAnimationFrames, lastStep, lastStep * DefaultRate };
	}

	MagicFlightStep advance(double elapsedMilliseconds, double framesPerMillisecond)
	{
		if (elapsedMilliseconds <= 0.0 || framesPerMillisecond <= 0.0)
		{
			return {};
		}
		if (mode == MagicTimingMode::FixedMilliseconds)
		{
			return { elapsedMilliseconds * framesPerMillisecond, false };
		}

		const double consumed = elapsedMilliseconds * framesPerMillisecond / DefaultRate;
		// Speed and save fields are floats. Ignore sub-microsecond roundoff at
		// a whole update boundary so it cannot add another collision frame.
		if (consumed + 0.001 >= remainingMilliseconds)
		{
			const double lastMove = remainingMovementFrames;
			remainingMilliseconds = remainingMovementFrames = 0.0;
			return { lastMove, true };
		}
		const double fraction = consumed / remainingMilliseconds;
		const double movement = remainingMovementFrames * fraction;
		remainingMilliseconds -= consumed;
		remainingMovementFrames -= movement;
		return { movement, false };
	}

private:
	static double durationAt60Hz(double count, int interval, double wait, double elapsed)
	{
		// Update k occurs at round(k * 1000 / 60) ms. The first update strictly
		// past a whole-ms threshold t is ceil((t + 0.5) * 60 / 1000).
		const auto after = [](double t)
		{
			return std::ceil((std::floor(t) + 0.5) * 60.0 / 1000.0);
		};
		// C# retains excess time, but consumes at most one frame per update.
		// For an integer interval the limiting threshold is either the first
		// (interval <= 16 ms) or the last (interval >= 17 ms).
		const double first = after(wait + std::max(0.0, interval - elapsed));
		const double last = std::max(first + count - 1.0, after(wait + count * interval - elapsed));
		// The update after the last decrement still moves the projectile.
		return std::round((last + 1.0) * 1000.0 / 60.0) - wait;
	}

	static double nativeSteps(double count, int interval, double elapsed, double remainder)
	{
		// A sample succeeds when floor(elapsed) > interval. Discard the whole
		// milliseconds, retaining only the fractional phase. A default step is
		// exactly 125/8 ms, so at most eight different phases can recur.
		const double threshold = static_cast<double>(interval) + 1.0;
		double steps = std::max(1.0, std::ceil((threshold - elapsed) * DefaultRate + remainder));
		double phase = elapsed + (steps - remainder) / DefaultRate;
		phase -= std::floor(phase);
		--count;
		double seenAt[8] = {};
		double stepsAt[8] = {};
		while (count > 0.0)
		{
			const auto index = static_cast<int>(phase * 8.0);
			if (seenAt[index] > 0.0)
			{
				const double period = seenAt[index] - count;
				const double cycles = std::floor(count / period);
				steps += cycles * (steps - stepsAt[index]);
				count -= cycles * period;
				if (count == 0.0)
				{
					break;
				}
			}
			seenAt[index] = count;
			stepsAt[index] = steps;
			const double next = std::ceil((threshold - phase) * DefaultRate);
			steps += next;
			phase += next / DefaultRate;
			phase -= std::floor(phase);
			--count;
		}
		return steps;
	}
};
