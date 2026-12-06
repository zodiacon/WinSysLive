#pragma once

#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>

// a distribution's totals at one of the WSL tab's frames
struct WslDistroSample {
	bool Running{ false };	// false: it wasn't running then (the graphs leave a gap)
	float Cpu{ 0 };			// percent of the WSL 2 VM's processors
	uint64_t Resident{ 0 };	// its processes' resident memory, bytes
	int Processes{ 0 };
	uint32_t Threads{ 0 };
	uint64_t VmUsed{ 0 }, VmTotal{ 0 };	// the VM's memory in use (MemTotal less MemAvailable) and in all, bytes
};

//
// A distribution's recent totals, which the WSL tab keeps for each distribution (a sample a frame, the last Capacity)
// and a distribution's sheet graphs (its Performance page, on the sheet's thread): so the lock. Header-only, tested.
//
class WslDistroHistory {
public:
	// the Performance page's graphs keep as many (PerfHistoryLength)
	static constexpr size_t Capacity = 120;

	void Push(WslDistroSample const& sample) {
		std::lock_guard lock(m_Lock);
		m_Samples.push_back(sample);
		if (m_Samples.size() > Capacity)
			m_Samples.pop_front();
		m_Count++;
	}

	// the samples pushed after the first count ones (those kept: at most Capacity), oldest first; count becomes the
	// number pushed so far, to ask with next time (0 at first: all kept)
	[[nodiscard]] std::vector<WslDistroSample> GetSince(uint64_t& count) const {
		std::lock_guard lock(m_Lock);
		uint64_t n = m_Count - (std::min)(count, m_Count);
		n = (std::min)(n, (uint64_t)m_Samples.size());
		count = m_Count;
		return { m_Samples.end() - (ptrdiff_t)n, m_Samples.end() };
	}

	[[nodiscard]] uint64_t GetCount() const {
		std::lock_guard lock(m_Lock);
		return m_Count;
	}

private:
	mutable std::mutex m_Lock;
	std::deque<WslDistroSample> m_Samples;
	uint64_t m_Count{ 0 };
};
