#pragma once

class AHUD;
class AOrthogonalBolt;
struct FOrthogonalHitResult;

namespace OrthogonalItemDebug
{
#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
	void Draw(AHUD& HUD, float Unit);
	void Record(const AOrthogonalBolt& Bolt, const FOrthogonalHitResult& Result, bool bPierce, bool bBounce);
#else
	inline void Draw(AHUD&, float) {}
	inline void Record(const AOrthogonalBolt&, const FOrthogonalHitResult&, bool, bool) {}
#endif
}
