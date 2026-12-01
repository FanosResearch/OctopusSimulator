#ifndef REQUESTSCHEDULER_RROF_H
#define REQUESTSCHEDULER_RROF_H

#include "../../src/RequestScheduler.h"
#include "../../src/RequestorsQueues.h"
#include <map>
#include <cstdlib>
#include <iostream>

using namespace std;
namespace MCsim
{
	class RequestScheduler_RROF : public RequestScheduler
	{
	private:

		RequestorsQueues * requestorsQueues;
		unsigned int requestorId;
		unsigned int requestId;
		unsigned int requestorsNum;
		unsigned int requestBank;
		bool requestFound;
		unsigned int requestIndex;
		bool loopFlag = true;
		unsigned int slot=0;
		vector<bool> requestorFlag;
		map<unsigned int, bool> bankFlag;
		bool stopFlag = true;
		unsigned int orig_core;
		// CLASP revision (A3): row-table value before each scheduled request, to undo it on preemption
		// (kept per bank: only the request currently occupying a bank can be preempted)
		struct PrevRow { uint64_t reqID; bool had; unsigned long row; unsigned int rank; unsigned int bank; };
		map<unsigned int, PrevRow> prevRow;
		uint64_t preemptions = 0;



	public:
		RequestScheduler_RROF(std::vector<RequestQueue *> &requestQueues, std::vector<CommandQueue *> &commandQueues, const std::map<unsigned int, bool> &requestorTable, RequestorsQueues & requestorsqueues) : RequestScheduler(requestQueues, commandQueues, requestorTable)
		{
			requestorsQueues = &requestorsqueues;
		}
		~RequestScheduler_RROF()
		{
			std::cerr << "CLASP: RROF bank preemptions: " << preemptions << std::endl;
		}

		void requestSchedule()
		{
			requestorsNum = requestorsQueues-> getRRQueueSize ();
			requestorFlag.clear();
			bankFlag.clear();
			loopFlag = true;
			slot=0;
			orig_core = -1;
			// init status of requestors queues in RequestorsFIFO
			for (unsigned int j=0; j < requestorsNum; j++)
			{
				requestorFlag.push_back(true);
			}
			// flag true for empty command bank queue
			for (unsigned int j=0; j < commandQueue.size(); j++)
			{
				if (commandQueue[j]->getSize(true) == 0)
				{
					bankFlag[j] = true;
				}
				else
				{
					bankFlag[j] =false;
				}	
			}
			
			// CLASP revision (A3): preemption, as in the GRROF MC of ECRTS'23. A FoQ request (slot 0, own or
			// inherited) whose bank is occupied by a lower-priority request that has not issued its CAS takes the
			// bank: the occupant's pending commands are dropped and it is rescheduled later. If the occupant had
			// already issued its ACT, its row stays open and the timing checker enforces tRAS before the PRE of the
			// FoQ request; otherwise the scheduler's row table is restored to the row actually open in the bank.
			for (unsigned int it = 0; it != requestorsNum; it++)
			{
				requestorId = requestorsQueues->getRRCore(it);
				if (requestorsQueues->getRequestorSize(requestorId) == 0)
					continue;
				requestId = requestorsQueues->getRequest(requestorId, 0, &orig_core);
				Request *hp = getRequestFromRequestQueues();
				if (!requestFound || hp == NULL)
					continue;
				unsigned int b = hp->bank;
				if (bankFlag[b] || commandQueue[b]->getSize(true) == 0)
					continue;
				BusPacket *front = commandQueue[b]->checkCommand(true, 0);
				uint64_t occ = front->reqID;
				if (occ == hp->reqID)
					continue;
				unsigned int occRank = 0, occSlot = 0;
				bool known = requestorsQueues->getPriority((unsigned int)occ, &occRank, &occSlot);
				if (known && occSlot == 0 && occRank <= it)
					continue; // occupant has higher or equal priority
				bool actPending = false;
				for (unsigned int k = 0; k < commandQueue[b]->getSize(true); k++)
				{
					BusPacket *c = commandQueue[b]->checkCommand(true, k);
					if (c->busPacketType == ACT)
						actPending = true;
				}
				uint64_t occRequestor = front->requestorID;
				for (unsigned int k = 0; k < commandQueue[b]->getSize(true); k++)
					delete commandQueue[b]->checkCommand(true, k); // never issued: not referenced elsewhere
				commandQueue[b]->clearQueue(true);
				auto pr = prevRow.find(b);
				if (actPending && pr != prevRow.end() && pr->second.reqID == occ)
				{
					if (pr->second.had)
						bankTable[pr->second.rank][pr->second.bank] = pr->second.row;
					else
						bankTable[pr->second.rank].erase(pr->second.bank);
				}
				requestQueue[0]->resetScheduledFlag((unsigned int)occRequestor, occ);
				bankFlag[b] = true;
				preemptions++;
				if (std::getenv("CLASP_DEBUG"))
					std::cerr << "CLASP preempt: bank " << b << " occupant " << occ << " (rank " << occRank << ", slot " << occSlot << (known ? "" : ", untracked") << (actPending ? ", ACT pending" : ", ACT issued") << ") by FoQ " << hp->reqID << " (rank " << it << ")" << std::endl;
			}

			while(loopFlag)
			{	
				for (unsigned int it=0; it != requestorsNum; it++) //iterate on RR queue, taking the oldest request from each requestor
			 	{
			 		requestorId = requestorsQueues->getRRCore(it);   //requestorID from RR queue
			 		scheduledRequest = NULL;
			 		if  (slot < requestorsQueues->getRequestorSize(requestorId) ) // There is a request in this slot
			 		{
						requestId = requestorsQueues->getRequest(requestorId, slot, &orig_core);
						scheduledRequest = getRequestFromRequestQueues(); //get this request from requestQueue
						if ((requestFound) && (scheduledRequest !=NULL)) // if the request is found in the request queues
						{
							if (bankFlag[scheduledRequest->bank] == true)  // command queue of the bank is empty
							{	
								if (isSchedulable(scheduledRequest, isRowHit(scheduledRequest)))
								{
									{ // CLASP revision (A3): remember the row-table entry this request overwrites
										unsigned int rr = scheduledRequest->addressMap[Rank], bb = scheduledRequest->addressMap[Bank];
										bool had = bankTable.count(rr) && bankTable[rr].count(bb);
										prevRow[scheduledRequest->bank] = PrevRow{scheduledRequest->reqID, had, had ? bankTable[rr][bb] : 0, rr, bb};
									}
									updateRowTable(scheduledRequest->addressMap[Rank], scheduledRequest->addressMap[Bank], scheduledRequest->row); // Update the open row table for the device
									updateRowTable(scheduledRequest->rank, scheduledRequest->bank, scheduledRequest->row);
									//requestQueue[requestBank]->removeRequest();
									scheduledRequest->scheduled = true;
									bankFlag[scheduledRequest->bank] = false; // store the new state of the command queue as not empty						
									
								}
								scheduledRequest = NULL;
							// }
							// else
							// { // support preemption if the oldest request reaches DRAM
							// 	if (slot == 0 && commandQueue[scheduledRequest->bank]->getSize(true) !=0)
							// 	{
							// 		BusPacket *temp_cmd = commandQueue[scheduledRequest->bank]->checkLastCommand(true);
						 	// 		if (scheduledRequest->requestSize/temp_cmd->size <=  commandQueue[scheduledRequest->bank]->getSize(true)) //perform pre-emption
						 	// 		{
							// 			std::cout << "Preemption case: bank: "<< scheduledRequest->bank<< " queueSize: "<< commandQueue[scheduledRequest->bank]->getSize(true) <<" reqID: "<< requestId << " coreID: "<< requestorId<< " removedRequest "<<  temp_cmd->reqID <<std::endl;
							// 			requestQueue[0]->resetScheduledFlag (temp_cmd->requestorID, temp_cmd->reqID);
							// 			commandQueue[scheduledRequest->bank]->clearQueue(true);

							// 			if (isSchedulable(scheduledRequest, isRowHit(scheduledRequest)))
							// 			{
							// 				updateRowTable(scheduledRequest->addressMap[Rank], scheduledRequest->addressMap[Bank], scheduledRequest->row); // Update the open row table for the device											
							// 				scheduledRequest->scheduled = true;
							// 				bankFlag[requestBank] = false; // store the new state of the command queue as not empty						
							// 			}					
							// 		}
							// 	}
								scheduledRequest = NULL;
							}
						}	
			 		}else
					{
						requestorFlag[it] = false;
					}
			 	}
				loopFlag  = false;
			 	slot++;
				// check if there are more requests in the queues
				for (unsigned int index=0; index <requestorFlag.size(); index++)
				{
					loopFlag = loopFlag || requestorFlag[index];
				}
			}
		}

		Request* getRequestFromRequestQueues()
		{
			Request *tempRequest;
			requestFound = false;
			unsigned int selected_core = (&orig_core == NULL) ? requestorId : orig_core;
			for(requestBank = 0; requestBank < requestQueue.size(); requestBank++)
			{
				for(requestIndex=0; requestIndex< requestQueue[requestBank]->getRequestorSize(true,selected_core);requestIndex++)
				{
					tempRequest = requestQueue[requestBank]->getRequestorRequest(selected_core, requestIndex);
					if(tempRequest->reqID == requestId && tempRequest->scheduled == false)
					{
						requestFound = true;
						return tempRequest;
					}
					else
					{
						requestFound = false;
						tempRequest = NULL;
					}
				}
			}
			return NULL;
		}
	};
} // namespace MCsim

#endif /* REQUESTSCHEDULER_DIRECT_H */
