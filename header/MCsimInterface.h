/*
 * File  :      MCsimInterface.h
 * Author:      Mohammed Ismail
 * Email :      ismaim22@mcmaster.ca
 *
 * Created On August 4, 2022
 *
 * Octopus adapter for the MCsim DRAM simulator (vendored from grrof under
 * src/MCsim/). Drop-in alternative to MainMemoryController: sits on the LLC<->DRAM
 * bus, forwards LLC read/write requests into MCsim, and returns read data when
 * MCsim's callback fires. Selected via `main_memory_type=MCsim` in the system config.
 */

#ifndef _MCsimInterface_H
#define _MCsimInterface_H

#include "ClockManager.h"
#include "CommunicationInterface.h"
#include "FRFCFS_Buffer.h"
#include "MCsim/MCsim.h" // the public facade (header/MCsim/), NOT the library-internal src/MCsim/src/MCsim.h

#include <string>
#include <vector>

namespace octopus
{
    class MCsimInterface : public ClockedObj
    {
    protected:
        int m_id;
        int m_llc_id;
        int m_llc_line_size;
        int m_num_cores = 0;
        // mcsim_bank_shift(i): the DRAM bank and bank-group fields are taken k bits higher in
        // the address than MCsim's AddressMapping puts them; the k bits above them take their
        // place (toMCsim()). 0 = MCsim's mapping unchanged.
        int m_bank_shift = 0;
        int m_swz_lo = 0, m_swz_w = 0;
        uint64_t toMCsim(uint64_t a) const;
        // MCsim requestor ids: the cores keep theirs (0 .. num_cores-1), LLC bank k (it owns its write-backs)
        // is num_cores + k. MCsim registers requestors 0 .. num_cores + banks - 1 as critical; an id outside
        // that table lands in MCsim's non-critical queue, which the FR-FCFS command scheduler never serves,
        // so the request would never be performed (issue #14)
        std::vector<int> m_llc_ids;
        unsigned requestorOf(int owner) const;

        uint64_t m_clk_cycle;
        uint64_t m_read_count;
        uint64_t m_write_count;        // writes MCsim performed (write_callback)
        uint64_t m_writes_accepted = 0;   // writes handed to MCsim
        static void reportAtExit();      // one line per controller: reads, writes accepted and performed

        std::vector<Message> m_pending_requests;
        std::vector<Message> m_output_buffer;

        CommunicationInterface *m_lower_interface; // toward the LLC (bus to DRAM)

        FRFCFS_Buffer<Message, MCsimInterface> *m_processing_queue;

        MCsim::MultiChannelMemorySystem *m_mcsim;

        virtual void cycleProcess();
        virtual void processLogic();
        virtual void addRequests2ProcessingQueue(FRFCFS_Buffer<Message, MCsimInterface> &buf);

        virtual void read_callback(unsigned, uint64_t, uint64_t);
        virtual void write_callback(unsigned, uint64_t, uint64_t);

    public:
        // mem_system names the scheduler config dir under src/MCsim/system/<name>/<name>.ini
        // (e.g. "FRFCFS"). Device is configured for DDR4-2400U, 8Gb x8.
        // clk_period is this object's ClockManager period and MUST equal the LLC's (the
        // memory controller it replaces): MCsim's update() is called once per tick and its
        // clock-domain crosser (DDR4-2400: 1.2 GHz) assumes one tick == one core cycle of
        // core_clock_mhz (mcsim_core_clock_mhz(i), default 2400). A smaller period over-clocks
        // DRAM relative to the cores (period 1 with 100-tick cores made a 40-DRAM-cycle
        // access complete within one core cycle); a wrong core_clock_mhz scales DRAM speed by
        // core_clock_mhz / the real core clock (gem5: set it to the CPU clock).
        // llc_ids: every LLC bank that sends this controller requests (default: llc_id alone).
        MCsimInterface(CommunicationInterface *lower_interface, int dram_id, int llc_id,
                       int num_cores, int block_size, uint64_t clk_period,
                       const std::string &mem_system = "FRFCFS", uint64_t core_clock_mhz = 2400,
                       int bank_shift = 0, const std::vector<int> &llc_ids = {});
        ~MCsimInterface();

        virtual void init();

        virtual FRFCFS_State getRequestState(const Message &, FRFCFS_State);
    };
}

#endif /* _MCsimInterface_H */
