/*
 * File  :      TripleBusInterface.h
 * Author:      Mohammed Ismail
 * Email :      ismaim22@mcmaster.ca
 *
 * Created On June 15, 2022
 */

#ifndef _TRIPLEBUSINTERFACE_H
#define _TRIPLEBUSINTERFACE_H

#include "BusInterface.h"

using namespace std;

namespace octopus
{
    class TripleBusInterface : public BusInterface
    {
    protected:
        vector<Message> m_tx_service_buffer;
        vector<Message> m_rx_service_buffer;
        vector<uint64_t> m_rx_service_seq;   // parallel to m_rx_service_buffer (see BusInterface)
        bool m_service_selected = false;     // last peek returned the service head

    public:
        TripleBusInterface(int id, int buffer_max_size);

        virtual bool peekMessage(Message *out_msg) override;
        virtual void popFrontMessage() override;
        // A response also must not overtake a back-invalidation to its line: the invalidation waits
        // in the service RX behind older requests, while the owner's data it caused is in the
        // response RX. Both RX buffers give up their matching messages, merged in bus order.
        virtual void takeRequestsAhead(const std::function<bool(const Message &)> &match, std::vector<Message> &out) override;

        virtual bool pushMessage(Message &msg, uint64_t cycle, MessageType type = MessageType::REQUEST) override;
        virtual bool pushMessage2RX(Message &msg, MessageType type = MessageType::REQUEST) override;
        virtual bool canAcceptRX(MessageType type = MessageType::REQUEST) override;
        
        static void getCongregatedServiceBuffers(vector<CommunicationInterface *>& interfaces, vector<vector<Message>*>* buffers);
    };
}

#endif /* _TRIPLEBUSINTERFACE_H */
