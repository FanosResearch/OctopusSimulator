/*
 * File  :      BusInterface.h
 * Author:      Mohammed Ismail
 * Email :      ismaim22@mcmaster.ca
 *
 * Created On April 5, 2022
 */

#ifndef _BUSINTERFACE_H
#define _BUSINTERFACE_H

#include "CommunicationInterface.h"

#include <vector>

using namespace std;

namespace octopus
{
    class BusInterface : public CommunicationInterface
    {
    protected:
        int m_buffer_selector;
        int m_buffer_max_size;

        vector<Message> m_tx_request_buffer;
        vector<Message> m_tx_response_buffer;
        vector<Message> m_rx_request_buffer;
        vector<Message> m_rx_response_buffer;

        // Bus-delivery order. Every pushMessage2RX (a delivery by a bus controller)
        // takes the next value of one global counter, so two messages delivered to
        // ANY interfaces compare the same way everywhere: this is the total order the
        // bus imposes, which every snooping controller must observe identically. The
        // per-buffer vectors run parallel to the RX buffers (same index).
        static uint64_t s_rx_delivery_seq;
        vector<uint64_t> m_rx_request_seq;
        vector<uint64_t> m_rx_response_seq;

        // Removes the messages of buf that the bus delivered before `before` and that match (in
        // order), adding them with their delivery numbers to got (takeRequestsAhead).
        static void takeAhead(vector<Message> &buf, vector<uint64_t> &seqs, uint64_t before,
                              const std::function<bool(const Message &)> &match, vector<std::pair<uint64_t, Message>> &got);

    public:
        BusInterface(int id, int buffer_max_size);

        virtual bool peekMessage(Message *out_msg) override;
        virtual void popFrontMessage() override;
        virtual bool pushMessage(Message &msg, uint64_t cycle, MessageType type = MessageType::REQUEST) override;
        virtual bool pushMessage2RX(Message &msg, MessageType type = MessageType::REQUEST) override;
        virtual bool canAcceptRX(MessageType type = MessageType::REQUEST) override;
        virtual int countRxDemand(const std::function<bool(const Message &)> &match) const override;
        virtual void takeRequestsAhead(const std::function<bool(const Message &)> &match, std::vector<Message> &out) override;
        virtual int txResponseFreeSlots() override { return m_buffer_max_size - (int)m_tx_response_buffer.size(); }

        static void getCongregatedBuffers(vector<CommunicationInterface *>& interfaces, bool request_buffer, vector<vector<Message>*>* buffers);
        
        virtual bool rollback(uint64_t address, uint64_t mask, Message *out_msg) override;
    };
}

#endif /* _BUSINTERFACE_H */
