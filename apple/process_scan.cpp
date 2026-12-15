/* Copyright 2026 Ruaneri Portela (ruaneriportela@outlook.com)

   Licensed under the Apache License, Version 2.0 (the "License");
   you may not use this file except in compliance with the License.
   You may obtain a copy of the License at

           http://www.apache.org/licenses/LICENSE-2.0

   Unless required by applicable law or agreed to in writing, software
   distributed under the License is distributed on an "AS IS" BASIS,
   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
   See the License for the specific language governing permissions and
   limitations under the License.
*/
#include "process_scan.hpp"

#include <libproc.h>
#include <sys/proc_info.h>
#include <unistd.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "core/api.hpp"

namespace {

std::vector<pid_t> listPids() {
	const int capacity = proc_listpids(PROC_ALL_PIDS, 0, nullptr, 0);
	if (capacity <= 0) return {};
	std::vector<pid_t> pids(static_cast<size_t>(capacity) / sizeof(pid_t) + 16);
	const int bytes = proc_listpids(PROC_ALL_PIDS, 0, pids.data(),
	                               static_cast<int>(pids.size() * sizeof(pid_t)));
	if (bytes <= 0) return {};
	pids.resize(static_cast<size_t>(bytes) / sizeof(pid_t));
	return pids;
}

bool ownedByCurrentUser(pid_t pid) {
	struct proc_bsdinfo info {};
	if (proc_pidinfo(pid, PROC_PIDTBSDINFO, 0, &info, sizeof(info)) !=
	    static_cast<int>(sizeof(info)))
		return false;
	return info.pbi_uid == getuid();
}

// Percorre as regiões mapeadas e normaliza os nomes de API encontrados nos
// caminhos (OpenCL.framework, Metal.framework, libvulkan, libGLX...). Só
// caminhos de bibliotecas entram: arquivos de dados com "Metal" no nome não
// são APIs.
std::string apisFor(pid_t pid) {
	std::string raw;
	uint64_t address = 0;
	for (;;) {
		struct proc_regionwithpathinfo info {};
		const int got = proc_pidinfo(pid, PROC_PIDREGIONPATHINFO, address, &info,
		                            sizeof(info));
		if (got < static_cast<int>(sizeof(info))) break;
		const std::string path(info.prp_vip.vip_path);
		const bool library =
		    path.find(".framework/") != std::string::npos ||
		    (path.size() > 6 && path.compare(path.size() - 6, 6, ".dylib") == 0) ||
		    path == "Metal" || path == "OpenCL" || path == "OpenGL" ||
		    path == "EGL" || path == "Vulkan";
		if (library) {
			if (!raw.empty()) raw += ",";
			raw += path;
		}
		const uint64_t next =
		    info.prp_prinfo.pri_address + info.prp_prinfo.pri_size;
		if (next <= address) break;
		address = next;
	}
	return gtop::api::canonicalList(raw);
}

} // namespace

const std::map<pid_t, MacApiProcess> &MacApiProcessScanner::refresh(
    const std::unordered_set<pid_t> &ignore) {
	const std::vector<pid_t> pids = listPids();
	const std::unordered_set<pid_t> alive(pids.begin(), pids.end());

	for (auto it = entries_.begin(); it != entries_.end();) {
		if (alive.count(it->first) == 0)
			it = entries_.erase(it);
		else
			++it;
	}
	for (auto it = scanned_.begin(); it != scanned_.end();) {
		if (alive.count(*it) == 0)
			it = scanned_.erase(it);
		else
			++it;
	}

	const pid_t self = getpid();
	std::vector<pid_t> candidates;
	for (const pid_t pid : pids) {
		if (pid <= 0 || pid == self) continue;
		if (ignore.count(pid) != 0) continue;
		if (scanned_.count(pid) != 0) continue;
		candidates.push_back(pid);
	}
	std::sort(candidates.begin(), candidates.end());

	std::size_t done = 0;
	for (const pid_t pid : candidates) {
		if (done >= batch_) break;
		if (!ownedByCurrentUser(pid)) {
			scanned_.insert(pid);
			continue;
		}
		scanned_.insert(pid);
		++done;
		const std::string apis = apisFor(pid);
		if (apis == "N/A") continue;
		char name[2 * MAXCOMLEN + 1]{};
		proc_name(pid, name, sizeof(name));
		entries_[pid] = MacApiProcess{pid, name, apis};
	}
	return entries_;
}
