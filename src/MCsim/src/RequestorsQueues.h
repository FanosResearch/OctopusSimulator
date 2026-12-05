#ifndef REQUESTORSQueues_H
#define REQUESTORSQueues_H

#include <vector>
#include <list>
#include <utility>
#include <map>
#include <unordered_map>
#include <iostream>
#include <algorithm>

#include <iostream>
#include <fstream>


using namespace std;

namespace MCsim
{
	class RequestorsQueues
	{
	private:

		typedef vector<pair <unsigned int, unsigned int>>  requestorQueue; // Queue of Requests< Request ID, removal count>
		map< unsigned int, requestorQueue > younger_requestorsQueues; // <coreID, Queue of requests>
		map< unsigned int, requestorQueue > oldest_requestorsQueues;
		vector <unsigned int> RROrder; // RR order <cores ID>

		typedef pair<unsigned int, pair<uint64_t,unsigned int>> unifyEntry; // <reqID, <CL address, CoreID>>
		list<unifyEntry> unifyQueue; // ordered by bus appearance — O(1) insert/erase
		unordered_map<unsigned int, list<unifyEntry>::iterator> unifyIterMap; // reqID → list iterator for O(1) removal
		unordered_map<unsigned int, pair<uint64_t,unsigned int>> unifyMap; // reqID → (addr, coreID) — O(1) lookup
		unordered_map<unsigned int, pair<unsigned int, bool>> requestIndex; // reqID → (coreID, isYounger) — O(1) existence check

		//static int n = 9;// 0arrival_time, 1req_bus, 2resp_bus1, 3LLC_access1, 4LLC_DRAM_bus, 5DRAM_access, 6LLC_access2, 7resp_bus2, 8smax
		typedef map <unsigned int, uint64_t> latencies; 

		map<unsigned int, latencies> WCL_logger;
		fstream file;
		uint64_t clock;
		bool pr_promote;
		string logger_path;

		// check for a core in the buffers
		bool isCoreExist(unsigned int coreID);	

		void printLogger (unsigned int coreID, unsigned int requestID);
		// --- CLASP revision (A1): priority inheritance bookkeeping ---
		unordered_map<unsigned int, unsigned int> promotedFrom; // reqID -> its own core (entry moved into another core's FoQ group)
		unordered_map<unsigned int, unsigned int> aliasIn;      // reqID -> inheriting core (alias of another core's FoQ request)
		unordered_map<unsigned int, bool> resolved;             // reqIDs whose dependency was resolved (never re-promoted)
		unordered_map<unsigned int, uint64_t> reqAddr;          // reqID -> cache-line address (logger)
		unordered_map<unsigned int, int> reqKind;               // reqID -> 0 demand, 1 L1 write-back, 2 LLC write-back
		unordered_map<unsigned int, unsigned int> reqOwner;     // reqID -> the core that issued it
		void handleOldestEmpty(unsigned int core);              // RR rotation when a core's FoQ group empties
		void insertByAge(unsigned int core, pair<unsigned int, unsigned int> entry);
		bool eraseFromOldest(unsigned int core, unsigned int requestID);
		int rrRank(unsigned int core);
		void printLoggerRow(unsigned int coreID, unsigned int requestID, bool final_row);

	public:
		// check for a request in the buffer
		int isRequestExist(unsigned int coreID, unsigned int requestID, unsigned int *core, bool *vector);
		RequestorsQueues();
		
		virtual ~RequestorsQueues();

		void update();
		void updateClk(uint64_t clk);
		void updateReqLogger(unsigned int requestID, int type);

		// insert request in the requestors queues
		bool addRequest(unsigned int coreID, unsigned int requestID,unsigned int phase, uint64_t reqAddr);
		//bool addRequest(unsigned int coreID, unsigned int requestID,unsigned int phase);

		// push request to the unified queue with their appearance order on request bus
		bool add2UnifiedQueue(unsigned int coreID, unsigned int requestID, uint64_t reqAddr);

		// get a request ID from a certain slot
		unsigned int getRequest(unsigned int coreID, unsigned int slot, unsigned int *orig_coreID);

		// Remove the served request, completed request, access with core ID
		void removeRequest(unsigned int coreID, unsigned int requestID);

		void setRemovalCount(unsigned int coreID, unsigned int requestID, unsigned int requestPhase);
		unsigned int getRemovalCount(unsigned int coreID, unsigned int requestID);

		// get the number of requests a requestor queue
		unsigned int getRequestorSize(unsigned int coreID);

		// Get RROder queue size
		unsigned int getRRQueueSize ();

		// Get CoreID of index in RROder queue
		unsigned int getRRCore (unsigned int index);	

		// remove requests and requestors queues
		void clearRequests();

		// if oldest Request promote the younger request
		void ifOldest_promote(unsigned int coreID, unsigned int requestID);
		// CLASP revision (A1): the RES stage of requestID completed, so requests depending on it no longer
		// wait for it; drop any priority it inherited (paper: Definition def:inheritPrio).
		void dependencyResolved(unsigned int requestID);
		// CLASP revision (C10/C15): request kind for the WCL logger (0 demand, 1 L1 write-back, 2 LLC write-back)
		void setRequestKind(unsigned int requestID, int kind);
		// An L1 write-back that lost its line before reaching the bus (II_a + Own_PutM -> I) carries no data and
		// is ignored by the LLC: it ends when its own PutM is seen on the bus.
		void dropStaleWriteBack(unsigned int coreID, unsigned int requestID);
		// CLASP revision (A3, MC preemption): GRROF priority of a request as (RR rank of the core whose FoQ group
		// or queue holds it, slot: 0 = FoQ group). Returns false if the request is not tracked (lowest priority).
		bool getPriority(unsigned int requestID, unsigned int *rank, unsigned int *slot);

		// set the logger path
		void setLoggerPath (string path);

	};
} // namespace MCsim
#endif
