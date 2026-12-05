#include "RequestorsQueues.h"

using namespace MCsim;

#define DEBUG(str) std::cerr << str << std::endl;



void RequestorsQueues::update()
{
	clock++;
}

void RequestorsQueues::updateClk(uint64_t clk)
{
	clock = clk;
}
void RequestorsQueues::setLoggerPath(string path)
{
	logger_path = path + "/WCL_logger.csv";
	file.open(logger_path,ios::out);
	// CLASP revision (C10/C15): one row per FoQ interval; Kind: 0 demand, 1 L1 write-back, 2 LLC write-back;
	// Final = 0 for a partial interval (the request temporarily stopped being FoQ, see insertByAge).
	file << "ReqID,Core,WCLatency,Arrival_Time,Finish_Time,Kind,Addr,Final" << endl;
}

RequestorsQueues::RequestorsQueues()
{
	clock = 0;
	pr_promote = 1;
}

RequestorsQueues::~RequestorsQueues()
{

	clearRequests();
	RROrder.clear();
}

// insert request in global queues
bool RequestorsQueues::addRequest(unsigned int coreID, unsigned int requestID,unsigned int phase, uint64_t reqAddr)
{
	if(!isCoreExist(coreID))
	{
		younger_requestorsQueues[coreID] = requestorQueue();
		oldest_requestorsQueues[coreID]= requestorQueue();
	}
	if(std::find(RROrder.begin(), RROrder.end(), coreID) == RROrder.end())
	{
		RROrder.push_back(coreID);
	}
	if (isRequestExist(coreID, requestID, NULL, NULL) >= 0)
	{
		DEBUG("Error RequestorsQueues: addRequest: Request is exist" << requestID << " " << coreID );
		//return true;
		exit(0);
	}
	this->reqAddr[requestID] = reqAddr; // CLASP revision: logger
	this->reqOwner[requestID] = coreID;
	if (oldest_requestorsQueues[coreID].size() > 0)
	{
		younger_requestorsQueues[coreID].push_back(make_pair(requestID,phase));
		requestIndex[requestID] = make_pair(coreID, true); // isYounger=true
	}
	else
	{
		oldest_requestorsQueues[coreID].push_back(make_pair(requestID,phase));
		requestIndex[requestID] = make_pair(coreID, false); // isYounger=false
		WCL_logger[requestID][0] = clock;
	}
	return true;
}

bool RequestorsQueues::add2UnifiedQueue(unsigned int coreID, unsigned int requestID, uint64_t reqAddr)
{
	if(pr_promote)
	{
		unifyQueue.push_back(make_pair(requestID, make_pair(reqAddr, coreID)));
		unifyIterMap[requestID] = std::prev(unifyQueue.end());
		unifyMap[requestID] = make_pair(reqAddr, coreID);
		return true;
	}
	return false;
}


void RequestorsQueues::updateReqLogger(unsigned int requestID, int type)
{
}

// get a request ID in a certain location
unsigned int RequestorsQueues::getRequest(unsigned int coreID, unsigned int slot, unsigned int *orig_coreID)
{
	*orig_coreID = coreID;
	if (slot == 0)
	{
		if (oldest_requestorsQueues[coreID].empty())
		{
			DEBUG("Error RequestorsQueues: getRequest: oldest queue is empty for core " << coreID);
			return 0;
		}
		unsigned int reqID = oldest_requestorsQueues[coreID].begin()->first;
		auto it = unifyMap.find(reqID);
		if (it != unifyMap.end())
		{
			*orig_coreID = it->second.second;
		}
		return reqID;
	}
	else
	{
		if (slot - 1 >= younger_requestorsQueues[coreID].size())
		{
			DEBUG("Error RequestorsQueues: getRequest: slot out of bounds for core " << coreID << " slot " << slot);
			return 0;
		}
		return (younger_requestorsQueues[coreID].begin()+slot-1)->first;
	}
}

// check for a core in the buffers
bool RequestorsQueues::isCoreExist(unsigned int coreID)
{
	if (oldest_requestorsQueues.find(coreID) == oldest_requestorsQueues.end())
	{
		return false;
	}
	else
	{
		return true;
	}
}

int RequestorsQueues::isRequestExist(unsigned int coreID, unsigned int requestID, unsigned int *core, bool *vector) //returns the request slot
{
	// Use requestIndex for O(1) lookup, but preserve original search semantics:
	// Original searches younger[coreID] first, then ALL oldest queues.
	auto idxIt = requestIndex.find(requestID);
	if (idxIt == requestIndex.end())
		return -1;

	unsigned int foundCore = idxIt->second.first;
	bool isYounger = idxIt->second.second;

	// CLASP revision: search the younger queue the index names. The original searched only the younger queue of the
	// given coreID, so a request held in another core's younger queue could never be removed and stalled that core.
	if (isYounger)
	{
		auto &q = younger_requestorsQueues[foundCore];
		for (unsigned int x = 0; x < q.size(); x++)
		{
			if (q[x].first == requestID)
			{
				if (core) *core = foundCore;
				if (vector) *vector = 1;
				return x;
			}
		}
	}
	// Original searched ALL oldest queues regardless of coreID
	if (!isYounger)
	{
		auto &q = oldest_requestorsQueues[foundCore];
		for (unsigned int x = 0; x < q.size(); x++)
		{
			if (q[x].first == requestID)
			{
				if (core) *core = foundCore;
				if (vector) *vector = 0;
				return x;
			}
		}
	}
	return -1;
}

// remove requests and requestors queues
void RequestorsQueues::clearRequests()
{
	for (auto it = younger_requestorsQueues.begin(); it != younger_requestorsQueues.end(); it++)
	{
		it->second.clear();
	}
	for (auto it = oldest_requestorsQueues.begin(); it != oldest_requestorsQueues.end(); it++)
	{
		it->second.clear();
	}
	younger_requestorsQueues.clear();
	oldest_requestorsQueues.clear();
	unifyQueue.clear();
	unifyIterMap.clear();
	unifyMap.clear();
	requestIndex.clear();
}

// Remove the served request, completed request, access with core ID
void RequestorsQueues::removeRequest(unsigned int coreID, unsigned int requestID)
{
	bool vector = false;
	unsigned int core = coreID;
	int index = isRequestExist(coreID,requestID, &core, &vector);
	if (index == -1)
	{
		DEBUG("Error RequestorsQueues: removeRequest: Request is not exist " << requestID << " " << coreID );
		return;
	}
	requestorQueue &q = vector ? younger_requestorsQueues[core] : oldest_requestorsQueues[core];
	q[index].second--;
	if (q[index].second != 0)
		return; // more stages pending (removal count)

	q.erase(q.begin()+index);
	requestIndex.erase(requestID);
	if(pr_promote)
	{
		unifyMap.erase(requestID);
		auto uit = unifyIterMap.find(requestID);
		if (uit != unifyIterMap.end())
		{
			unifyQueue.erase(uit->second);
			unifyIterMap.erase(uit);
		}
	}
	// CLASP revision (C10/C15): log the FoQ interval of every request that was FoQ of its own core
	// (previously only the request removed last from a FoQ group was logged).
	if (WCL_logger.find(requestID) != WCL_logger.end())
	{
		printLoggerRow(core, requestID, true);
		WCL_logger.erase(requestID);
	}
	// CLASP revision (A1): drop an alias held in another core's FoQ group
	auto a = aliasIn.find(requestID);
	if (a != aliasIn.end())
	{
		unsigned int pc = a->second;
		aliasIn.erase(a);
		if (eraseFromOldest(pc, requestID) && oldest_requestorsQueues[pc].empty() && pc != core)
			handleOldestEmpty(pc);
	}
	promotedFrom.erase(requestID);
	resolved.erase(requestID);
	reqKind.erase(requestID);
	reqAddr.erase(requestID);
	reqOwner.erase(requestID);

	if (!vector && oldest_requestorsQueues[core].empty())
		handleOldestEmpty(core);
}

void RequestorsQueues::printLogger (unsigned int coreID, unsigned int requestID)
{
	printLoggerRow(coreID, requestID, true);
}

void RequestorsQueues::printLoggerRow(unsigned int coreID, unsigned int requestID, bool final_row)
{
	uint64_t start = WCL_logger[requestID][0];
	int kind = (reqKind.find(requestID) != reqKind.end()) ? reqKind[requestID] : 0;
	uint64_t addr = (reqAddr.find(requestID) != reqAddr.end()) ? reqAddr[requestID] : 0;
	file << requestID << "," << coreID << "," << (clock - start) << "," << start << "," << clock
	     << "," << kind << "," << addr << "," << (final_row ? 1 : 0) << endl;
}

void RequestorsQueues::setRemovalCount(unsigned int coreID, unsigned int requestID, unsigned int count)
{
	bool vector;
	unsigned int core;
	int index = isRequestExist(coreID,requestID, &core, &vector);
	if(vector && index > -1)
	{
		younger_requestorsQueues[core][index].second = count;
	}
	else if (!vector && index > -1)
	{
		oldest_requestorsQueues[core][index].second = count;
	}
	if (index == -1)
	{
		DEBUG("Error RequestorsQueues: setRemovalCount: Request is not exist " << requestID << " " << coreID );
		return;
	}
}


unsigned int RequestorsQueues::getRemovalCount (unsigned int coreID, unsigned int requestID)
{
	bool vector;
	unsigned int core;
	int index = isRequestExist(coreID,requestID, &core, &vector);

	if(vector && index > -1)
	{
		return younger_requestorsQueues[core][index].second;
	}
	else if (!vector && index > -1)
	{
		return oldest_requestorsQueues[core][index].second;
	}
	if (index == -1)
	{
		DEBUG("Error RequestorsQueues: getRemovalCount: Request is not exist " << requestID << " " << coreID );
		return -1;
	}
	return -1;
}

unsigned int RequestorsQueues::getRequestorSize(unsigned int coreID)
{
	if(oldest_requestorsQueues[coreID].size() > 0)
		return younger_requestorsQueues[coreID].size()+1;
	else
		return 0;
}

// Get RROder queue size
unsigned int RequestorsQueues::getRRQueueSize ()
{
	return RROrder.size();
}

// Get CoreID of index in RROder queue
unsigned int RequestorsQueues::getRRCore (unsigned int index)
{
	return RROrder[index];
}	

void RequestorsQueues::ifOldest_promote(unsigned int coreID, unsigned int requestID)
{
	// CLASP revision (A1): priority inheritance (paper: Definition def:inheritPrio).
	// Called when requestID stalls at the LLC on a line in a transient state. If requestID is the core's
	// own FoQ request (last entry of the core's FoQ group), every earlier in-flight request to the same line
	// whose dependency is not yet resolved inherits the FoQ priority of coreID:
	//  - a non-FoQ request of its own core is moved into coreID's FoQ group (as before);
	//  - the FoQ request of a core behind coreID in the RR order gets an alias in coreID's FoQ group
	//    (new: previously such predecessors were not elevated);
	//  - requests that already inherited, or whose dependency is resolved, are skipped.
	// Fixed: the original test `younger_req_indx > 0` skipped the oldest non-FoQ request of the other core.
	if(!pr_promote)
		return;
	requestorQueue &grp = oldest_requestorsQueues[coreID];
	if (grp.empty() || grp.back().first != requestID)
		return;
	auto mapIt = unifyMap.find(requestID);
	if (mapIt == unifyMap.end())
		return;
	uint64_t Request_cl = mapIt->second.first;

	for (auto it = unifyQueue.begin(); it != unifyQueue.end(); it++) // requests in their order of arrival
	{
		unsigned int pred_id = it->first;
		uint64_t pred_cl = it->second.first;
		unsigned int pred_core = it->second.second;
		if (pred_id == requestID) break;
		if (pred_cl != Request_cl) continue;
		if (resolved.count(pred_id) || promotedFrom.count(pred_id) || aliasIn.count(pred_id)) continue;

		bool vector = false;
		unsigned int core = pred_core;
		int idx = isRequestExist(pred_core, pred_id, &core, &vector);
		if (idx < 0) continue;
		if (vector)
		{
			pair<unsigned int, unsigned int> entry = younger_requestorsQueues[core][idx];
			grp.insert(grp.end()-1, entry);
			younger_requestorsQueues[core].erase(younger_requestorsQueues[core].begin()+idx);
			requestIndex[pred_id] = make_pair(coreID, false);
			promotedFrom[pred_id] = core;
		}
		else if (core != coreID && rrRank(core) > rrRank(coreID))
		{
			grp.insert(grp.end()-1, make_pair(pred_id, 0u)); // alias; the request stays in its own core's group
			aliasIn[pred_id] = coreID;
		}
	}
}

void RequestorsQueues::dependencyResolved(unsigned int requestID)
{
	// CLASP revision (A1): inheritance lasts only until the dependency is resolved, i.e., until the RES
	// stage of requestID completes; its remaining stages use its own GRROF priority.
	if(!pr_promote)
		return;
	resolved[requestID] = true;
	auto a = aliasIn.find(requestID);
	if (a != aliasIn.end())
	{
		unsigned int pc = a->second;
		aliasIn.erase(a);
		if (eraseFromOldest(pc, requestID) && oldest_requestorsQueues[pc].empty())
			handleOldestEmpty(pc);
	}
	auto p = promotedFrom.find(requestID);
	if (p != promotedFrom.end())
	{
		unsigned int orig = p->second;
		promotedFrom.erase(p);
		auto ix = requestIndex.find(requestID);
		if (ix == requestIndex.end())
			return; // already completed
		unsigned int pc = ix->second.first;
		requestorQueue &grp = oldest_requestorsQueues[pc];
		for (unsigned int i = 0; i < grp.size(); i++)
		{
			if (grp[i].first == requestID)
			{
				pair<unsigned int, unsigned int> entry = grp[i];
				grp.erase(grp.begin()+i);
				insertByAge(orig, entry);
				break;
			}
		}
		if (grp.empty())
			handleOldestEmpty(pc);
	}
}

void RequestorsQueues::setRequestKind(unsigned int requestID, int kind)
{
	reqKind[requestID] = kind;
}

void RequestorsQueues::dropStaleWriteBack(unsigned int coreID, unsigned int requestID)
{
	bool vector = false;
	unsigned int core = coreID;
	int index = isRequestExist(coreID, requestID, &core, &vector);
	if (index < 0)
		return; // not tracked (e.g., not an end-to-end configuration)
	requestorQueue &q = vector ? younger_requestorsQueues[core] : oldest_requestorsQueues[core];
	q[index].second = 1; // no further stage will report it
	removeRequest(coreID, requestID);
}

void RequestorsQueues::handleOldestEmpty(unsigned int core)
{
	// RR rotation (moved out of removeRequest): the core leaves the RR queue and re-enters at the tail
	// if it still has in-flight requests; its oldest remaining request becomes FoQ.
	RROrder.erase(remove(RROrder.begin(), RROrder.end(), core), RROrder.end());
	if (younger_requestorsQueues[core].size() > 0)
	{
		RROrder.push_back(core);
		oldest_requestorsQueues[core].push_back(younger_requestorsQueues[core][0]);
		requestIndex[younger_requestorsQueues[core][0].first] = make_pair(core, false);
		younger_requestorsQueues[core].erase(younger_requestorsQueues[core].begin());
		WCL_logger[oldest_requestorsQueues[core][0].first][0] = clock;
	}
}

void RequestorsQueues::insertByAge(unsigned int core, pair<unsigned int, unsigned int> entry)
{
	// Re-insert a request whose inherited priority ended into its own core, at its age position
	// (request IDs increase with arrival time).
	if(!isCoreExist(core))
	{
		younger_requestorsQueues[core] = requestorQueue();
		oldest_requestorsQueues[core] = requestorQueue();
	}
	requestorQueue &old = oldest_requestorsQueues[core];
	requestorQueue &yng = younger_requestorsQueues[core];
	if (old.empty())
	{
		old.push_back(entry);
		requestIndex[entry.first] = make_pair(core, false);
		WCL_logger[entry.first][0] = clock;
		if(std::find(RROrder.begin(), RROrder.end(), core) == RROrder.end())
			RROrder.push_back(core);
		return;
	}
	// The group may also hold requests of other cores that inherited this core's priority (promoted entries and
	// aliases). Only the core's own FoQ request can be displaced; inherited entries stay in the group.
	int own = -1;
	for (int i = (int)old.size() - 1; i >= 0; i--)
	{
		unsigned int id = old[i].first;
		auto ow = reqOwner.find(id);
		if (ow != reqOwner.end() && ow->second == core && !promotedFrom.count(id) && !aliasIn.count(id))
		{
			own = i;
			break;
		}
	}
	if (own < 0)
	{
		// No own FoQ request (the group holds only inherited entries): the returning request is the core's FoQ.
		old.push_back(entry);
		requestIndex[entry.first] = make_pair(core, false);
		WCL_logger[entry.first][0] = clock;
		return;
	}
	if (entry.first < old[own].first)
	{
		// The returning request is older than the core's current FoQ request: by definition it is the FoQ
		// request again. The displaced one logs a partial FoQ interval and goes back to the younger queue.
		pair<unsigned int, unsigned int> prev = old[own];
		if (WCL_logger.find(prev.first) != WCL_logger.end())
		{
			printLoggerRow(core, prev.first, false);
			WCL_logger.erase(prev.first);
		}
		old[own] = entry;
		requestIndex[entry.first] = make_pair(core, false);
		WCL_logger[entry.first][0] = clock;
		entry = prev;
	}
	auto pos = yng.begin();
	while (pos != yng.end() && pos->first < entry.first) pos++;
	yng.insert(pos, entry);
	requestIndex[entry.first] = make_pair(core, true);
}

bool RequestorsQueues::eraseFromOldest(unsigned int core, unsigned int requestID)
{
	requestorQueue &grp = oldest_requestorsQueues[core];
	for (unsigned int i = 0; i < grp.size(); i++)
	{
		if (grp[i].first == requestID)
		{
			grp.erase(grp.begin()+i);
			return true;
		}
	}
	return false;
}

int RequestorsQueues::rrRank(unsigned int core)
{
	for (unsigned int i = 0; i < RROrder.size(); i++)
		if (RROrder[i] == core) return (int)i;
	return (int)RROrder.size();
}

bool RequestorsQueues::getPriority(unsigned int requestID, unsigned int *rank, unsigned int *slot)
{
	auto ix = requestIndex.find(requestID);
	if (ix == requestIndex.end())
		return false;
	unsigned int core = ix->second.first;
	bool isYounger = ix->second.second;
	unsigned int r = (unsigned int)rrRank(core);
	unsigned int s = 0;
	if (isYounger)
	{
		requestorQueue &q = younger_requestorsQueues[core];
		for (unsigned int i = 0; i < q.size(); i++)
			if (q[i].first == requestID) { s = i + 1; break; }
	}
	// in a FoQ group (own FoQ or inherited): slot 0
	auto a = aliasIn.find(requestID);
	if (a != aliasIn.end())
	{
		unsigned int ar = (unsigned int)rrRank(a->second);
		if (s > 0 || ar < r) { r = ar; s = 0; }
	}
	*rank = r;
	*slot = s;
	return true;
}
