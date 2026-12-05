#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace locus::core {
enum class TaikoWeight {
    Stream, Pendulum, Echo, Anchor, Contour, Drift, TwoVoices,
    Diagonals, StrongHits, AudioAttacks, Downbeats, Texture,
    Comfort, Retrigger, Coordination, Recovery, HandAlternation, Balance,
    Jacks, Reversals, Overlap, DiagonalJacks, DiagonalReversals,
    Motifs, Composition,
    RateDiagonals, RateJacks, RateReversals, RateTrills, RateAnchors, RateStreams, Count
};

class TaikoWeights {
public:
    static constexpr int count=static_cast<int>(TaikoWeight::Count);
    static constexpr int firstRate=static_cast<int>(TaikoWeight::RateDiagonals);
    static constexpr int rateCount=count-firstRate;
    bool HasDistribution() const noexcept { return activeRates_!=0; }
    // The reversal slot remains in v1 presets, but is no longer configurable.
    static constexpr unsigned reversalEvent=1u<<(static_cast<int>(TaikoWeight::RateReversals)-firstRate);
    unsigned ForbiddenEvents() const noexcept { return forbiddenRates_|reversalEvent; }
    static constexpr bool LegacyReversalWeight(TaikoWeight key) noexcept {
        return key==TaikoWeight::Reversals || key==TaikoWeight::DiagonalReversals ||
            key==TaikoWeight::RateReversals;
    }
    double EventCost(int event) const noexcept { return eventCosts_[event]; }
    // One coefficient range for the generator, manual input and sliders.
    static constexpr double maxValue=10.;
    static constexpr double Default(TaikoWeight key) noexcept {
        switch (key) {
            case TaikoWeight::StrongHits: return 4.5;
            case TaikoWeight::AudioAttacks: return 4.;
            case TaikoWeight::Comfort: return 1.2;
            case TaikoWeight::Recovery: return .85;
            case TaikoWeight::HandAlternation: return .45;
            case TaikoWeight::Jacks: return 2.;
            case TaikoWeight::Reversals: return 1.4;
            case TaikoWeight::Overlap: return 2.;
            case TaikoWeight::DiagonalJacks: return 2.8;
            case TaikoWeight::DiagonalReversals: return 2.6; // reserved preset slot
            case TaikoWeight::RateReversals: return 0.;
            default: return 1.;
        }
    }
    TaikoWeights() {
        for (int i=0;i<count;++i) values_[i]=Default(static_cast<TaikoWeight>(i));
    }
    double Value(TaikoWeight key) const noexcept { return values_[static_cast<std::size_t>(key)]; }
    // Existing composite terms use a relative multiplier. Single-coefficient
    // controls expose the actual coefficient above, preserving default output.
    double operator[](TaikoWeight key) const noexcept {
        return Default(key)>0. ? Value(key)/Default(key) : 0.;
    }
    void Set(TaikoWeight key,double value) noexcept {
        if (!std::isfinite(value) || LegacyReversalWeight(key)) return;
        const auto index=static_cast<int>(key);
        value=std::clamp(value,0.,maxValue);
        values_[index]=value;
        if (index>=firstRate) {
            const auto event=index-firstRate;
            const unsigned bit=1u<<event;
            if (value==1.) activeRates_&=~bit;
            else activeRates_|=bit;
            if (value==0.) forbiddenRates_|=bit;
            else forbiddenRates_&=~bit;
            // Zero is a separate lexicographic constraint, not a large
            // arbitrary penalty that could be outweighed by other settings.
            eventCosts_[event]=value==0. ? 0. : -3.*std::log(value);
        }
    }
    bool operator==(const TaikoWeights& other) const { return values_==other.values_; }
private:
    std::array<double,count> values_{};
    std::array<double,rateCount> eventCosts_{};
    unsigned activeRates_=0,forbiddenRates_=0;
};
inline const TaikoWeights kDefaultTaikoWeights{};
}
