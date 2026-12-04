/*
 * File  :      BaseController.h
 * Author:      Mohammed Ismail
 * Email :      ismaim22@mcmaster.ca
 *
 * Created On Sep 13, 2023
 */

#ifndef _BaseController_H
#define _BaseController_H

#include <set>
#include "CommunicationInterface.h"
#include "CacheDataHandler.h"
#include "CacheXml.h"
#include "ClockManager.h"
#include "Initializable.h"
#include "Configurable.h"
#include "DebugPrint.h"

#include "Protocols.h"
#include "FRFCFS_Buffer.h"
#include "Logger.h"

#include <functional>
#include <ostream>
#include <string>
#include <queue>
#include <vector>
#include <map>

namespace octopus
{
    class ExternalCPU;
    class BaseController : public ClockedObj, public Initializable, public Configurable
    {
    protected:
        int m_id;
        int m_shared_memory_id;
        // Home map and bank group live in the data handler's AddressMap (design doc s5).
        // home_ids(vi) lists the LLC banks, home_interleave_shift(i) the granularity (0 =
        // consecutive lines alternate). Absent = the single m_shared_memory_id, today's system.
        // Called by every constructor that creates m_data_handler.
        void installHomeMap();
        int  homeOf(uint64_t addr) const { return m_data_handler->addressMap().home(addr); }
        bool isHome(int id) const { return m_data_handler->addressMap().isHome(id); }
        // A bank serves only the broadcasts that name it (s4.4).
        bool notForThisBank(const Message &msg) const;

        // Perfect-LLC knob (default 0 = off). When 1, this controller never issues
        // to the memory above it: a miss's fetch is synthesized locally and looped
        // back as an upper-interface data response (no bus transport, no DRAM
        // latency), and a dirty eviction's write-back to memory is dropped. Set
        // only on the LLC (llc_controller.perfect_llc). Models the "perfect LLC"
        // assumption of predictable-coherence analyses. Allocation/eviction are
        // unchanged, so a perfect-vs-real run isolates exactly the DRAM leg.
        int m_perfect_llc;
        // writeback_dirty_only(i), default 1 (0: every write-back the protocol issues): a memory write-back is
        // sent only if the data it carries is dirty (Message::dirty) or, carrying none, this cache's copy is
        // (GenericCacheLine::dirty). Clean data equals memory's, and nothing waits on a dropped write (no
        // K_MEM_WACK is expected).
        int m_wb_dirty_only = 1;
        uint64_t m_clean_wb_dropped = 0;
        bool dropCleanWriteBack(const Message *msg);
        // lines whose memory write was cancelled and taken back as the fill (CacheController_End2End's TX
        // rollback): memory never got that data, so the refilled line is dirty, unlike a fill forwarded from a
        // write that still goes to memory (forwardFromMemWrite)
        std::set<uint64_t> m_cancelled_mem_writes;
        // A CPU Store makes the L1's copy dirty when the L1 answers it (whether or not the Store carries bytes:
        // the trace CPU sends them only under OCTOPUS_VALUE_CHECK). On a miss the answer can precede the line's
        // installation (the line update is a transition's last action): the bit is then applied at the update.
        std::set<uint64_t> m_store_dirty_pending;
        void markStoreDirty(const Message &cpu_req);

        // Design B logging role for this controller (L1 by default; the LLC is
        // tagged via setLogRole). Used to stamp self-describing timeline events.
        Logger::Role m_log_role = Logger::Role::L1;

        uint64_t m_cache_cycle;

        CommunicationInterface *m_lower_interface; // A pointer to the lower Interface FIFO
        CommunicationInterface *m_upper_interface; // A pointer to the upper Interface FIFO

        CacheDataHandler *m_data_handler;              // A pointer to Private cache //Data Handler
        CoherenceProtocolHandler *m_protocol; // A pointer to Cache Coherence Protocol

        // This queue is used mainly to serialize messages that come from different sources
        FRFCFS_Buffer<Message, CoherenceProtocolHandler> *m_processing_queue;
        int m_processing_queue_size;   // demand admission bound of that queue (-1 = none)
        // Set when an external core model (the gem5 bridge) drives this L1.
        // Receives the commit of each CPU request and the loss of any
        // readable line; NULL in the standalone simulator.
        ExternalCPU *m_cpu_port = NULL;
        uint64_t m_data_read_failures = 0;   // responses built without line data
        // Occupancy diagnostics, reported at the end of a run (reportOccupancy):
        // cycles a popped request was turned away by canAdmitRequest (MSHR or
        // write-back buffer full), interconnect intakes refused because the
        // demand queue was at its bound, and the queue's peak occupancy.
        uint64_t m_admit_fail_cycles = 0;
        uint64_t m_intake_refusals = 0;
        uint64_t m_requests_taken_ahead = 0;   // queued ahead of a later response to their line (#16)
        int m_queue_peak = 0;
        static std::vector<BaseController *> s_controllers;   // every controller built, for the report

        // key is the msg.addr & mask(nbits of CacheLineSize) and the value is vector of Messages
        // to ensure order of requests of the same cache line
        std::map<uint64_t, std::vector<Message>> m_pending_requests;

        //An array of action functions of this class an its derived ones
        std::vector<std::function<void(void*)>> action_functions;

        DebugPrint* dprint;

        virtual void cycleProcess();
        virtual void processLogic();
        virtual void addRequests2ProcessingQueue(FRFCFS_Buffer<Message, CoherenceProtocolHandler> &);
        // after a lower-interface message is admitted to the queue: the LLC_QUEUE trace record and
        // the LLC mechanism trackers (arrival state, per-line gate); every intake calls it
        void noteQueueArrival(const Message &msg, FRFCFS_Buffer<Message, CoherenceProtocolHandler> &buf);

        // Diagnostics: OCTOPUS_HANG_DUMP=<cycles> dumps this controller's queues to
        // stderr once it has processed nothing for that many cycles (deadlock triage).
        uint64_t m_last_progress_cycle = 0;
        bool m_hang_dumped = false;
        virtual void dumpState();

        // Structural admission gate. Returns false when a ready request must be
        // held back (e.g., the derived controller has no free MSHR/PWB entry for
        // a new miss). Default: always admit. Overridden by CacheController.
        virtual bool canAdmitRequest(Message &msg) { return true; }
        // Pipelined data array: lets the derived controller take a ready
        // message off the FSM path and apply its event only once the array
        // has absorbed its bytes. Default: never.
        virtual bool deferForDataArray(Message &msg) { return false; }
        virtual void traceMsg(const char *what, const Message &msg) {}   // debug trace hook (CacheController)

        virtual uint64_t getAddressKey(uint64_t addr);

        virtual void hitAction(void *);
        virtual void removePendingAndRespond(void *);
        virtual void addtoPendingRequests(void *);
        virtual void sendBusRequest(void *);
        virtual void performWriteBack(void *);
        virtual void updateCacheLine(void *);

    public:
        // This controller is one of the LLC banks of `banks` (the cores' home map): it serves only
        // what names it (s4.4) and indexes its sets with the bank digit removed (s5.2).
        void setBanks(const Interleave &banks);
        // After the partitions are built (system construction): an LLC with an MSHR partition
        // gates its cores' demand requests at the bus (s6.10). No-op without one.
        virtual void installDemandGate() {}
        const Interleave &homeMap() const { return m_data_handler->addressMap().homeMap(); }
        BaseController(ParametersMap map, CommunicationInterface *upper_interface, 
                       CommunicationInterface *lower_interface, string pname = "",
                       string config_path = string(CONFIGURATION_PATH) + string(CACHECONTROLLERS),
                       string name = STRINGIFY(BaseController));
        ~BaseController();

        virtual void init();
        void setCpuPort(ExternalCPU *port) { m_cpu_port = port; }
        // One line per controller that ever refused or stalled: how close the
        // queue, MSHR and write-back bounds came to binding in this run.
        static void reportOccupancy(std::ostream &os);
        // Mirror of a classic cache's blocked CPU port. `outstanding` is the
        // number of the external core's requests accepted and not yet
        // answered. The queue bound is read as the total the core is credited
        // with: an accepted request holds a credit until its response,
        // whether it waits in this queue, in the pending table, or on its way
        // back, so every buffer between the core and this controller is
        // bounded by that same number. The L1 controller adds its MSHR and
        // write-back-buffer bounds.
        virtual bool demandAdmissionBlocked(int outstanding) const;
        // Fatal diagnostic for a response that needs line data the array no
        // longer holds (replaces a memcpy from NULL).
        void dataArrayReadFailed(const char *where, const Message *msg);
        int demandQueueSize() const { return m_processing_queue_size; }

        // Design B: tag this controller's logging role (e.g. LLC). Default is L1.
        void setLogRole(Logger::Role role) { m_log_role = role; }

        virtual void initialize(uint64_t address, const uint8_t* data, int size) {} //for Initializable
        virtual void read(uint64_t address, uint8_t* data) {} //for Initializable
    };
}

#endif /* _BaseController_H */
