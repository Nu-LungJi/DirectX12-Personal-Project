#include "EngineCPUAnalyzer.h"
ENGINE_USE

ENGINE_START

namespace {
    struct CPUProfileSourceKey final {
        std::string_view    m_sName{};
        std::string_view    m_sFile{};

        std::uint_least32_t m_iLine = 0;
        std::uint_least32_t m_iColumn = 0;

        std::thread::id     m_ThreadID{};

        bool operator==(const CPUProfileSourceKey&) const = default;
    };
    
    struct CPUProfileSourceKeyHash final {
        std::size_t operator()(const CPUProfileSourceKey& Key) const noexcept {
            std::size_t Seed = std::hash<std::string_view>{}(Key.m_sName);

            const auto Combine = [&](std::size_t Value) {
                Seed ^= Value + static_cast<std::size_t>(0x9e3779b97f4a7c15ULL) + (Seed << 6) + (Seed >> 2);
            };

            Combine(std::hash<std::string_view>     {}(Key.m_sFile));
            Combine(std::hash<std::uint_least32_t>  {}(Key.m_iLine));
            Combine(std::hash<std::uint_least32_t>  {}(Key.m_iColumn));
            Combine(std::hash<std::thread::id>      {}(Key.m_ThreadID));

            return Seed;
        }
    };
    
    struct CPUProfileFrameTotals final {
        std::source_location m_Location{};

        CPUProfileDuration   m_Inclusive{};
        CPUProfileDuration   m_Exclusive{};

        std::uint64_t        m_iStartedCalls = 0;
        std::uint64_t        m_iSegments = 0;
    };
}

namespace {
    using TimeInterval = std::pair<CPUProfileTimePoint, CPUProfileTimePoint>;

    CPUProfileDuration Get_Duration(CPUProfileTimePoint Start, CPUProfileTimePoint End) noexcept {
        if (End <= Start) return CPUProfileDuration::zero();

        return std::chrono::duration_cast<CPUProfileDuration>(End - Start);
    }

    CPUProfileDuration Get_Covered_Duration(std::vector<TimeInterval>& Intervals) {
        if (Intervals.empty()) return CPUProfileDuration::zero();

        std::sort(Intervals.begin(), Intervals.end(),
            [](const TimeInterval& A, const TimeInterval& B) { return A.first < B.first; }
        );

        auto CurrentStart = Intervals[0].first;
        auto CurrentEnd = Intervals[0].second;

        CPUProfileDuration Total{};

        for (std::size_t i = 1; i < Intervals.size(); ++i) {
            const auto& [Start, End] = Intervals[i];

            if (Start <= CurrentEnd) CurrentEnd = std::max(CurrentEnd, End);
            else {
                Total += Get_Duration(CurrentStart, CurrentEnd);

                CurrentStart = Start;
                CurrentEnd = End;
            }
        }

        Total += Get_Duration(CurrentStart, CurrentEnd);

        return Total;
    }
}
ENGINE_END

CPUProfileFrameAnalysis EngineCPUAnalyzer::Analyze_Frame(const CPUProfileFrame& Frame) {
    CPUProfileFrameAnalysis Analysis{};
    
    Analysis.m_FrameID = Frame.m_FrameID;
    Analysis.m_FrameTime = Get_Duration(Frame.m_StartTime, Frame.m_EndTime);
    Analysis.m_bHasDroppedSegments = Frame.m_DroppedRecordSegments > 0;
    Analysis.m_ThreadAnalysisList.reserve(Frame.m_Threads.size());
    
    for (const auto& Thread : Frame.m_Threads)
    {
        CPUProfileThreadAnalysis ThreadAnalysis{};

        ThreadAnalysis.m_ThreadID = Thread.m_ThreadID;

        const auto& Records = Thread.m_Records;

        ThreadAnalysis.m_ScopeTimeList.resize(Records.size());

        // Direct-child intervals for each record.
        std::vector<std::vector<TimeInterval>> ChildIntervals(Records.size());

        // 1. Calculate inclusive time.
        for (std::size_t i = 0; i < Records.size(); ++i) {
            const auto& Record = Records[i];
            auto& Timing = ThreadAnalysis.m_ScopeTimeList[i];

            if (Record.m_EndTime < Record.m_StartTime) {
                Timing.m_ValidHierarchy = false;
                Analysis.m_bHasInvalidHierarchy = true;
                continue;
            }

            Timing.m_InclusiveTime = Get_Duration(Record.m_StartTime, Record.m_EndTime);
            Timing.m_ExclusiveTime = Timing.m_InclusiveTime;
        }
        
        // 2. Collect each parent's direct-child intervals.
        for (std::size_t i = 0; i < Records.size(); ++i)
        {
            const auto& Record = Records[i];
            const std::uint32_t ParentIndex = Record.m_iParentIndex;

            if (ParentIndex == InvalidCPUProfileIndex) {
                if (Record.m_iDepth != 0) {
                    ThreadAnalysis.m_ScopeTimeList[i].m_ValidHierarchy = false;
                    Analysis.m_bHasInvalidHierarchy = true;
                }

                continue;
            }

            // Parents must precede children in the
            // recorded scope array.
            if (ParentIndex >= i || Record.m_iDepth != Records[ParentIndex].m_iDepth + 1 ||
                Record.m_CurrentThreadID != Records[ParentIndex].m_CurrentThreadID) {
                ThreadAnalysis.m_ScopeTimeList[i].m_ValidHierarchy = false;
                Analysis.m_bHasInvalidHierarchy = true;
                
                continue;
            }

            const auto& Parent = Records[ParentIndex];
            
            if (Record.m_StartTime < Parent.m_StartTime || Record.m_EndTime > Parent.m_EndTime) {
                ThreadAnalysis.m_ScopeTimeList[i].m_ValidHierarchy = false;
                Analysis.m_bHasInvalidHierarchy = true;
                continue;
            }
        }

        // 3. Subtract covered child intervals.
        for (std::size_t i = 0; i < Records.size(); ++i)
        {
            auto& Timing = ThreadAnalysis.m_ScopeTimeList[i];

            const auto CoveredTime = Get_Covered_Duration(ChildIntervals[i]);

            Timing.m_ExclusiveTime = std::max(
                Timing.m_InclusiveTime - CoveredTime,
                CPUProfileDuration::zero()
            );
        }

        Analysis.m_ThreadAnalysisList.emplace_back(std::move(ThreadAnalysis));
    }

    return Analysis;
}

std::vector<CPUProfileFunctionStatistics> EngineCPUAnalyzer::Analyze_FrameList(
    const std::vector<std::shared_ptr<const CPUProfileFrame>>& FrameList) {
    using StatisticsMap = std::unordered_map<
        CPUProfileSourceKey,
        CPUProfileFunctionStatistics,
        CPUProfileSourceKeyHash
    >;
    
    StatisticsMap Aggregated;
    
    for (const auto& Frame : FrameList) {
        if (!Frame) continue;

        const auto Analysis = Analyze_Frame(*Frame);

        using FrameMap = std::unordered_map<
            CPUProfileSourceKey,
            CPUProfileFrameTotals,
            CPUProfileSourceKeyHash
        >;

        FrameMap FrameTotals;

        // 1. Sum identical scope locations within the current frame.
        for (std::size_t t = 0; t < Frame->m_Threads.size(); ++t) {
            const auto& Thread = Frame->m_Threads[t];
            const auto& Timings = Analysis.m_ThreadAnalysisList[t].m_ScopeTimeList;

            for (std::size_t i = 0; i < Thread.m_Records.size(); ++i) {
                const auto& Record = Thread.m_Records[i];
                const auto& Timing = Timings[i];

                if (!Timing.m_ValidHierarchy) continue;

                CPUProfileSourceKey Key{};

                Key.m_sName = Record.m_sWorkName;
                Key.m_sFile = Record.m_CodeLocation.file_name();
                Key.m_iLine = Record.m_CodeLocation.line();
                Key.m_iColumn = Record.m_CodeLocation.column();
                Key.m_ThreadID = Thread.m_ThreadID;

                auto& Total = FrameTotals[Key];

                Total.m_Location = Record.m_CodeLocation;
                Total.m_Inclusive += Timing.m_InclusiveTime;
                Total.m_Exclusive += Timing.m_ExclusiveTime;
                Total.m_iStartedCalls += Record.m_bStartedInFrame ? 1u : 0u;

                ++Total.m_iSegments;
            }
        }

        // 2. Merge this frame's totals into the selected frame-range statistics.
        for (const auto& [Key, Total] : FrameTotals) {
            auto [It, Inserted] = Aggregated.try_emplace(Key);

            auto& Stats = It->second;

            if (Inserted) {
                Stats.m_sName = Key.m_sName;
                Stats.m_Location = Total.m_Location;
                Stats.m_ThreadID = Key.m_ThreadID;

                Stats.m_MinFrameInclusive = Total.m_Inclusive;
                Stats.m_MaxFrameInclusive = Total.m_Inclusive;
            }
            else {
                Stats.m_MinFrameInclusive = std::min(Stats.m_MinFrameInclusive, Total.m_Inclusive);
                Stats.m_MaxFrameInclusive = std::max(Stats.m_MaxFrameInclusive, Total.m_Inclusive);
            }

            Stats.m_TotalInclusive += Total.m_Inclusive;
            Stats.m_TotalExclusive += Total.m_Exclusive;

            Stats.m_iStartedCalls += Total.m_iStartedCalls;
            Stats.m_iSegmentCount += Total.m_iSegments;

            ++Stats.m_iActiveFrames;
        }
    }

    // 3. Calculate averages and return the results.
    std::vector<CPUProfileFunctionStatistics> Results;

    Results.reserve(Aggregated.size());

    for (auto& [Key, Stats] : Aggregated) {
        if (Stats.m_iActiveFrames > 0) {
            Stats.m_AverageFrameInclusive = Stats.m_TotalInclusive /
                static_cast<CPUProfileDuration::rep>(Stats.m_iActiveFrames);
        }

        Results.emplace_back(std::move(Stats));
    }

    // Most expensive scope locations first.
    std::sort(Results.begin(), Results.end(), [](const auto& A, const auto& B) {
            return A.m_TotalInclusive > B.m_TotalInclusive;
        }
    );

    return Results;
}
