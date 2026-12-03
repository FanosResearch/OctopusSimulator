/*
 * File  :      RRArbiter.cpp
 * Author:      Mohammed Ismail
 * Email :      ismaim22@mcmaster.ca
 *
 * Created On April 21, 2022
 */

#include "../../header/Arbiters/RRArbiter.h"

namespace ns3
{
    RRArbiter::RRArbiter(vector<int> *candidates_ids, int arbiter_period) : Arbiter(candidates_ids, arbiter_period)
    {
        candidate_id = 0;
    }

    RRArbiter::~RRArbiter()
    {
    }

    // CLASP revision: the RR turns cover the requestors (candidates, e.g. the cores) plus ONE extra agent standing
    // for the shared level (the LLC). A message belongs to a requestor if that requestor owns it; every message whose
    // owner is not a requestor (e.g. a core's reply to an LLC-initiated recall, owner = LLC bank) belongs to the LLC
    // agent. Before, such messages never matched a turn and were never sent: the L1 TX FIFO overflowed
    // ("FIFO is Full", simulator exit) or the system stalled. In a turn, the agent's oldest message is sent.
    bool RRArbiter::isCandidate(uint64_t id)
    {
        for (int c : *m_candidates_ids)
            if ((uint64_t)c == id)
                return true;
        return false;
    }

    bool RRArbiter::coreElect(vector<vector<Message> *> &buffers, Message *out_msg)
    {
        int best_buf = -1, best_idx = -1;
        uint64_t best_cycle = 0;
        for (int i = 0; i < (int)buffers.size(); i++)
        {
            for (int m = 0; m < (int)buffers[i]->size(); m++)
            {
                const Message &msg = buffers[i]->at(m);
                bool mine = (candidate_id == LLC_AGENT) ? !isCandidate(msg.owner) : (msg.owner == candidate_id);
                if (mine)
                {
                    if (best_buf == -1 || msg.cycle < best_cycle)
                    {
                        best_buf = i;
                        best_idx = m;
                        best_cycle = msg.cycle;
                    }
                    break; // FIFO buffer: the first match is this buffer's oldest message of the agent
                }
            }
        }
        if (best_buf == -1)
            return false;
        out_msg->copy(buffers[best_buf]->at(best_idx));
        buffers[best_buf]->erase(buffers[best_buf]->begin() + best_idx);
        return true;
    }

    bool RRArbiter::elect(uint64_t cycle_number, vector<vector<Message> *> &buffers, Message *out_msg)
    {
        for (int i = 0; i < (int)m_candidates_ids->size() + 1; i++) // requestors + the LLC agent
        {
            candidate_id = selectCandidate(cycle_number);
            if (coreElect(buffers, out_msg))
                return true;
        }
        return false;
    }

    bool RRArbiter::forceElect(uint64_t cycle_number, vector<vector<Message> *> &buffers, Message *out_msg)
    {
        return coreElect(buffers, out_msg);
    }

    uint64_t RRArbiter::selectCandidate(uint64_t cycle_number)
    {
        candidate_index = (candidate_index + 1) % (m_candidates_ids->size() + 1);
        if (candidate_index == (int)m_candidates_ids->size())
            return LLC_AGENT;
        return m_candidates_ids->at(candidate_index);
    }
}