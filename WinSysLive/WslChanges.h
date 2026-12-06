#pragma once

#include <WinSys/Wsl.h>
#include <unordered_map>

//
// A distribution's process changes from one frame to the next, for History and Alerts (WslWatch takes them from each
// frame): the processes started and exited since the previous frame (a process is its PID and start: a PID reused is
// an exit and a start) and each process's CPU, the share of all of the VM's processors since the previous frame, as
// the WSL tab has it. The first frame's processes are the baseline unless told otherwise (a distribution seen stopped
// before: they started with it). Apart from the watcher so the tests can take it (Tests\WslTests.cpp).
//
class WslChanges {
public:
	struct Exited {
		uint32_t Pid{ 0 }, ParentPid{ 0 };
		std::wstring Name, User, CommandLine;
		int64_t Start{ 0 };	// FILETIME
	};

	// the next frame; firstIsBaseline matters for the first only
	void Apply(WinSys::WslFrame const& frame, uint32_t clockTicks, bool firstIsBaseline = true) {
		m_Started.clear();
		m_Exited.clear();
		m_Cpu.assign(frame.Processes.size(), std::nullopt);
		uint64_t totalDelta = m_Loaded && frame.CpuTotalTicks > m_PrevTotal ? frame.CpuTotalTicks - m_PrevTotal : 0;
		m_PrevTotal = frame.CpuTotalTicks;
		bool starts = m_Loaded || !firstIsBaseline;
		std::unordered_map<uint32_t, Known> known;
		known.reserve(frame.Processes.size());
		for (size_t i = 0; i < frame.Processes.size(); i++) {
			auto& p = frame.Processes[i];
			auto ticks = p.UserTicks + p.SystemTicks;
			if (auto it = m_Known.find(p.Pid); it != m_Known.end() && it->second.StartTicks == p.StartTicks) {
				if (totalDelta && ticks >= it->second.Ticks)
					m_Cpu[i] = 100.0 * double(ticks - it->second.Ticks) / double(totalDelta);
			}
			else if (starts)
				m_Started.push_back(i);
			known[p.Pid] = { p.StartTicks, ticks, p.ParentPid, p.Name, p.User, p.CommandLine,
				p.StartTime(frame.UptimeSeconds, frame.ReadTime, clockTicks) };
		}
		for (auto& [pid, k] : m_Known)
			if (auto it = known.find(pid); it == known.end() || it->second.StartTicks != k.StartTicks)
				m_Exited.push_back({ pid, k.ParentPid, k.Name, k.User, k.CommandLine, k.Start });
		m_Known = std::move(known);
		m_Loaded = true;
	}

	// this frame's new processes: indexes into its Processes
	[[nodiscard]] std::vector<size_t> const& GetStarted() const {
		return m_Started;
	}
	// the processes the previous frame had and this one doesn't
	[[nodiscard]] std::vector<Exited> const& GetExited() const {
		return m_Exited;
	}
	// percent, by index into the frame's Processes; nothing for a process the previous frame didn't have
	[[nodiscard]] std::optional<double> GetCpu(size_t index) const {
		return index < m_Cpu.size() ? m_Cpu[index] : std::nullopt;
	}

private:
	struct Known {
		uint64_t StartTicks{ 0 }, Ticks{ 0 };
		uint32_t ParentPid{ 0 };
		std::wstring Name, User, CommandLine;
		int64_t Start{ 0 };
	};
	std::unordered_map<uint32_t, Known> m_Known;	// by PID
	uint64_t m_PrevTotal{ 0 };
	bool m_Loaded{ false };
	std::vector<size_t> m_Started;
	std::vector<Exited> m_Exited;
	std::vector<std::optional<double>> m_Cpu;
};
