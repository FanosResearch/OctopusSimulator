/*
 * File  :      SplitBusController.cpp
 * Author:      Mohammed Ismail
 * Email :      ismaim22@mcmaster.ca
 *
 * Created On April 10, 2022
 */

#include "../../header/Interconnect/SplitBusController.h"
#include "../../header/RequestorsQueues.h"

using namespace std;
namespace ns3
{
    SplitBusController::SplitBusController(vector<CommunicationInterface *> *interfaces, vector<int> *lower_level_ids, string memArb) : BusController(interfaces, lower_level_ids, memArb)
    {
        if (memArb == "TDM")
        {
            m_arbiters.push_back(new TDMArbiter(m_lower_level_ids, m_request_latency));
            m_arbiters.push_back(new TDMArbiter(m_lower_level_ids, m_response_latency));
        } else if (memArb == "FCFS" || memArb == "FRFCFS")
        {
            m_arbiters.push_back(new FCFSArbiter(m_lower_level_ids, m_request_latency));
            m_arbiters.push_back(new FCFSArbiter(m_lower_level_ids, m_response_latency));
        } else if (memArb == "RROF")
        {
            m_arbiters.push_back(new RROFArbiter(m_lower_level_ids, m_request_latency));
            m_arbiters.push_back(new RROFArbiter(m_lower_level_ids, m_response_latency));
        }else if (memArb == "RR")
        {
            m_arbiters.push_back(new RRArbiter(m_lower_level_ids, m_request_latency));
            m_arbiters.push_back(new RRArbiter(m_lower_level_ids, m_response_latency));
        }

        clk_in_slot_req = 0;
        message_available_req = false;
        BusInterface::getCongregatedBuffers(*m_interfaces, true, &buffers_req);

        clk_in_slot_resp = 0;
        message_available_resp = false;
        BusInterface::getCongregatedBuffers(*m_interfaces, false, &buffers_resp);
    }

    SplitBusController::~SplitBusController()
    {
    }

    void SplitBusController::busStep(uint64_t cycle_number)
    {
        requestBusStep(cycle_number);
        responseBusStep(cycle_number);
    }

    void SplitBusController::requestBusStep(uint64_t cycle_number)
    {
        if (clk_in_slot_req == 0)
        {
            message_available_req = m_arbiters[(int)BusType::RequestBus]->elect(cycle_number, buffers_req, &elected_msg_req);
        }
        else if (clk_in_slot_req == (m_request_latency - 1))
        {
            if (message_available_req)
            {
                // Atomic broadcast: consume the elected message only once it can be
                // delivered to ALL receivers. If any receiver's RX buffer is full,
                // hold it and retry next cycle -- never partially deliver or drop.
                if (broadcast(elected_msg_req))
                {
                    // add Request to Unified queue by their appearance order on Request bus
                    RequestorsQueues::getReqQObj()->getRequestorsQueues()->add2UnifiedQueue(elected_msg_req.owner, elected_msg_req.msg_id, elected_msg_req.addr);
                    message_available_req = false;
                }
            }
        }

        if (message_available_req)
        {
            // Advance toward the broadcast slot; once there, stay put to retry a
            // failed broadcast rather than wrapping to 0 (which would re-elect and
            // drop the still-undelivered message).
            if (clk_in_slot_req < (m_request_latency - 1))
                clk_in_slot_req++;
        }
        else
            clk_in_slot_req = 0;
    }

    void SplitBusController::responseBusStep(uint64_t cycle_number)
    {
        if (clk_in_slot_resp == 0)
            message_available_resp = m_arbiters[(int)BusType::ResponseBus]->elect(cycle_number, buffers_resp, &elected_msg_resp);
        else if (clk_in_slot_resp == (m_response_latency - 1))
        {
            if (message_available_resp)
            {
                send(elected_msg_resp);
                message_available_resp = false;
            }
        }

        if (message_available_resp)
            clk_in_slot_resp = (clk_in_slot_resp + 1) % m_response_latency;
        else
            clk_in_slot_resp = 0;
    }
}
