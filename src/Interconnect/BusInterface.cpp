/*
 * File  :      BusInterface.cpp
 * Author:      Mohammed Ismail
 * Email :      ismaim22@mcmaster.ca
 *
 * Created On April 5, 2022
 */

#include "../../header/Interconnect/BusInterface.h"

namespace octopus
{
    uint64_t BusInterface::s_rx_delivery_seq = 0;

    BusInterface::BusInterface(int id, int buffer_max_size) : CommunicationInterface(id)
    {
        m_buffer_selector = -1;
        m_buffer_max_size = buffer_max_size;
    }

    bool BusInterface::peekMessage(Message *out_msg)
    {
        for (int i = 0; i < 2; i++) // iterate twice to check both buffers
        {
            if (!m_rx_request_buffer.empty() && m_buffer_selector != 0)
            {
                out_msg->copy(m_rx_request_buffer[0]);
                m_buffer_selector = 0;
                return true;
            }

            if (!m_rx_response_buffer.empty() && m_buffer_selector != 1)
            {
                out_msg->copy(m_rx_response_buffer[0]);
                m_buffer_selector = 1;
                return true;
            }
            m_buffer_selector = -1;
        }

        return false;
    }

    void BusInterface::popFrontMessage()
    {
        if (m_buffer_selector == 0)
        {
            m_rx_request_buffer.erase(m_rx_request_buffer.begin());
            m_rx_request_seq.erase(m_rx_request_seq.begin());
        }
        else if (m_buffer_selector == 1)
        {
            m_rx_response_buffer.erase(m_rx_response_buffer.begin());
            m_rx_response_seq.erase(m_rx_response_seq.begin());
        }
    }

    bool BusInterface::pushMessage(Message &msg, uint64_t cycle = 0, MessageType type)
    {
        if (cycle != 0)
            msg.cycle = cycle;
        msg.from = m_interface_id;

        if (type == MessageType::REQUEST && (int)m_tx_request_buffer.size() < m_buffer_max_size)
        {
            m_tx_request_buffer.push_back(msg);
            return true;
        }
        else if (type == MessageType::DATA_RESPONSE && (int)m_tx_response_buffer.size() < m_buffer_max_size)
        {
            m_tx_response_buffer.push_back(msg);
            return true;
        }

        return false;
    }

    bool BusInterface::pushMessage2RX(Message &msg, MessageType type)
    {
        // The RX cap back-pressures ONLY demand requests (GetS/GetM). Service
        // traffic -- writebacks (PutM), data responses -- is ALWAYS accepted
        // (bounded upstream by MSHR/PWB); rejecting it would starve the queues it
        // drains and deadlock.
        if (type == MessageType::REQUEST)
        {
            if (msg.isDemandRequest() && (int)m_rx_request_buffer.size() >= m_buffer_max_size)
                return false;
            m_rx_request_buffer.push_back(msg);
            m_rx_request_seq.push_back(++s_rx_delivery_seq);
            return true;
        }
        else if (type == MessageType::DATA_RESPONSE)
        {
            m_rx_response_buffer.push_back(msg);
            m_rx_response_seq.push_back(++s_rx_delivery_seq);
            return true;
        }

        return false;
    }

    bool BusInterface::canAcceptRX(MessageType type)
    {
        // Space check only -- no mutation. Only demand requests are bounded here
        // (broadcast calls this solely for demand snoops); service traffic and
        // data responses are always acceptable.
        if (type == MessageType::REQUEST)
            return (int)m_rx_request_buffer.size() < m_buffer_max_size;
        else if (type == MessageType::DATA_RESPONSE)
            return true;
        return false;
    }

    int BusInterface::countRxDemand(const std::function<bool(const Message &)> &match) const
    {
        int n = 0;
        for (const Message &m : m_rx_request_buffer)
            if (m.isDemandRequest() && match(m)) n++;
        return n;
    }

    void BusInterface::takeAhead(vector<Message> &buf, vector<uint64_t> &seqs, uint64_t before,
                                 const std::function<bool(const Message &)> &match, vector<std::pair<uint64_t, Message>> &got)
    {
        for (size_t i = 0; i < buf.size() && seqs[i] < before;)
            if (match(buf[i]))
            {
                got.emplace_back(seqs[i], buf[i]);
                buf.erase(buf.begin() + i);
                seqs.erase(seqs.begin() + i);
            }
            else
                i++;
    }

    void BusInterface::takeRequestsAhead(const std::function<bool(const Message &)> &match, std::vector<Message> &out)
    {
        if (m_buffer_selector != 1 || m_rx_response_seq.empty())
            return;   // the peeked message is a request: the request RX is already in order
        vector<std::pair<uint64_t, Message>> got;
        takeAhead(m_rx_request_buffer, m_rx_request_seq, m_rx_response_seq[0], match, got);
        for (auto &g : got)
            out.push_back(g.second);
    }

    void BusInterface::getCongregatedBuffers(vector<CommunicationInterface *>& interfaces, bool request_buffer, vector<vector<Message>*>* buffers)
    {
        for(int i = 0; i < (int)interfaces.size(); i++)
        {
            if(request_buffer)
                buffers->push_back(&((BusInterface*)interfaces[i])->m_tx_request_buffer);
            else
                buffers->push_back(&((BusInterface*)interfaces[i])->m_tx_response_buffer);
        }
    }

    bool BusInterface::rollback(uint64_t address, uint64_t mask, Message *out_msg)
    {
        for(int i = 0; i < (int)m_tx_request_buffer.size(); i++)
        {
            uint64_t comp1 = address & ~(mask - 1);
            uint64_t comp2 = m_tx_request_buffer[i].addr & ~(mask - 1);
            if(comp1 == comp2)
            {
                *out_msg = m_tx_request_buffer[i];
                m_tx_request_buffer.erase(m_tx_request_buffer.begin() + i);
                return true;
            }
        }

        for(int i = 0; i < (int)m_tx_response_buffer.size(); i++)
        {
            uint64_t comp1 = address & ~(mask - 1);
            uint64_t comp2 = m_tx_response_buffer[i].addr & ~(mask - 1);
            if(comp1 == comp2)
            {
                *out_msg = m_tx_response_buffer[i];
                m_tx_response_buffer.erase(m_tx_response_buffer.begin() + i);
                return true;
            }
        }
        
        return false;
    }
}