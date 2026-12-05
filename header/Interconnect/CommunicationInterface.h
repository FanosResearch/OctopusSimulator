/*
 * File  :      CommunicationInterface.h
 * Author:      Mohammed Ismail
 * Email :      ismaim22@mcmaster.ca
 *
 * Created On July 16, 2021
 */

#ifndef _COMMUNICATIONINTERFACE_H
#define _COMMUNICATIONINTERFACE_H

#include <functional>
#include <iostream>
#include <stdint.h>
#include <string.h>
#include <vector>

enum MessageType
{
    REQUEST,
    DATA_RESPONSE,
    SERVICE_REQUEST,
};

class Message
{
public:
    uint64_t msg_id = 0; // Check if this can be removed and replaced by the addr
    uint64_t addr = 0;
    uint64_t cycle = 0;
    uint64_t complementary_value = 0;
    uint64_t complementary_value2 = 0;
    uint16_t owner = 0;
    uint16_t from = 0;

    std::vector<uint16_t> to;

    enum Source
    {
        LOWER_INTERCONNECT = 0,
        UPPER_INTERCONNECT,
        SELF
    } source;

    uint8_t *data = NULL;
    uint16_t data_size = 0;

    // Producer-assigned classification (docs/MessageEncoding.md). The protocol decoders never
    // read it; the event trace (OCTOPUS_TRACE) and the viewer do. 0 = not tagged (e.g. the
    // directory protocols).
    enum Kind : uint8_t { K_UNKNOWN = 0, K_DEMAND, K_GETS, K_GETM, K_PUTM, K_INV, K_MEM_READ, K_EVICT,
                          K_WB_DATA, K_WB_INV, K_SUPPLY, K_SUPPLY_DEFERRED, K_RESP, K_FILL, K_FILL_ROLLBACK, K_MEM_WRITE,
                          // directory protocols (docs/Trace.md): a sharer's PutS, the home's forward
                          // (FwdGetS/FwdGetM) and the acknowledgements (InvAck, PutAck)
                          K_PUTS, K_FWD, K_ACK };
    uint8_t kind = K_UNKNOWN;
    // the data is newer than memory's copy: the sender's line was dirty (GenericCacheLine::dirty) or the data
    // came from such a message. Set where a cache copies its line into a message; ORed into the receiver's bit
    bool dirty = false;

    Message(uint64_t msg_id = 0, uint64_t addr = 0, uint64_t cycle = 0, uint64_t complementary_value = 0, uint16_t owner = 0)
    {
        this->msg_id = msg_id;
        this->addr = addr;
        this->cycle = cycle;
        this->complementary_value = complementary_value;
        this->owner = owner;

        this->source = LOWER_INTERCONNECT;
        this->to.clear();

        data = NULL;
    }

    Message(const Message &M2)
    {
        this->copy(M2);
    }

    ~Message()
    {
        if (this->data != NULL)
            delete[] this->data;
    }

    void copy(const Message &M2)
    {
        msg_id = M2.msg_id;
        addr = M2.addr;
        cycle = M2.cycle;
        complementary_value = M2.complementary_value;
        complementary_value2 = M2.complementary_value2;
        owner = M2.owner;
        source = M2.source;
        from = M2.from;
        to = M2.to;
        data_size = M2.data_size;
        kind = M2.kind;
        dirty = M2.dirty;

        if (M2.data != NULL)
            this->copy(M2.data, M2.data_size);
        else
        {
            if (this->data != NULL)
                delete[] this->data;
            this->data = NULL;
        }
    }

    void copy(const uint8_t *data, uint16_t size = 64)
    {
        if (this->data != NULL)
            delete[] this->data;
        this->data = new uint8_t[size]; // TODO: constant 8 should be converted to cache line size
        this->data_size = size;

        memcpy(this->data, data, size);
    }

    Message &operator=(const Message &M2)
    {
        // Guard self assignment
        if (this == &M2)
            return *this;

        this->copy(M2);
        return *this;
    }

    // A demand coherence request from a core/L1: a CPU Load/Store at an L1, or a
    // GetS/GetM at the LLC (complementary_value 0 = GetS/Load, 1 = GetM/Store). These
    // arrive on the LOWER interface and carry no data. Service traffic -- data
    // responses (data != NULL), writebacks (PUTM = 2) and back-invalidations
    // (INV = 10) -- are NOT demand requests. Only demand requests are subject to
    // per-cache-line FCFS ordering at the controller; service traffic must be free to
    // advance transients (e.g. an eviction's Own_Invalidation) regardless of order.
    bool isDemandRequest() const
    {
        return source == Source::LOWER_INTERCONNECT && data == NULL &&
               (complementary_value == 0 || complementary_value == 1);
    }

    // A back-invalidation (INV = 10), carrying no data. Ordered together with
    // demand requests under per-line FCFS so an eviction's invalidation cannot
    // leapfrog an OLDER demand request to the same line (which would evict the
    // line out from under earlier-broadcast GetS/GetM and orphan them). Data
    // responses stay exempt so they can still advance waiting transients.
    bool isInvalidation() const
    {
        return complementary_value == 10 && data == NULL;   // REQUEST_TYPE_INV
    }
};

class CommunicationInterface
{
public:
    const int m_interface_id;

    CommunicationInterface(int id) : m_interface_id(id) {}
    virtual ~CommunicationInterface() {}

    virtual bool peekMessage(Message *out_msg) = 0;
    virtual void popFrontMessage() = 0;
    virtual bool pushMessage(Message &msg, uint64_t cycle = 0, MessageType type = MessageType::REQUEST) = 0;
    virtual bool pushMessage2RX(Message &msg, MessageType type = MessageType::REQUEST) { return false; }

    // Whether an RX push of this type would succeed (space in the receive buffer)
    // WITHOUT mutating anything. Used for atomic broadcast: a snoop must be
    // deliverable to EVERY receiver before it is delivered to any. Default =
    // always acceptable (unbounded interconnects have no receive bound).
    virtual bool canAcceptRX(MessageType type = MessageType::REQUEST) { return true; }

    // Free slots left in this interface's outgoing (TX) response buffer. Drives
    // bus-level flow control: the request bus serializes no new coherence
    // transaction while any response buffer's free space has fallen into its
    // in-flight reserve, so a response emitted by an already-broadcast transaction
    // never overflows. Default = effectively unbounded (non-bus interconnects).
    virtual int txResponseFreeSlots() { return 1 << 30; }

    // MSHR partition back-pressure (docs/LLC_Banking_and_Partitioning_Design.md s6.10). A cache
    // whose partition limits each core's misses sets m_demand_gate on the interface its demand
    // requests arrive on; a bus that honours gates (m_demand_gating, set by SplitBusController)
    // puts a demand request on the bus only when every receiver's gate admits it, so a refused
    // request stays in its sender. countRxDemand counts the queued demand requests that match.
    std::function<bool(const Message &)> m_demand_gate;
    bool m_demand_gating = false;
    bool admitsDemand(const Message &m) const { return !m_demand_gate || m_demand_gate(m); }
    virtual int countRxDemand(const std::function<bool(const Message &)> &match) const { return 0; }

    // Per-line delivery order with a capped processing queue. A demand request that finds the
    // queue full stays in the request RX (and a back-invalidation stays behind it), but a
    // response is always taken, so a queue of stalled requests can drain. A response the bus
    // delivered after a request or invalidation to the same line must not reach the controller
    // first: the other snoopers already acted on it (#16, #17). Called after peekMessage returned
    // a response, this removes the messages that match and that the bus delivered before it,
    // oldest first, for the controller to queue ahead of it.
    virtual void takeRequestsAhead(const std::function<bool(const Message &)> &match, std::vector<Message> &out) {}

    virtual bool rollback(uint64_t address, uint64_t mask, Message *out_msg) { return false; }
    
    virtual bool operator == (CommunicationInterface const& a) const
    {
        return (this->m_interface_id == a.m_interface_id);
    }
    virtual bool operator == (const int id) const
    {
        return (this->m_interface_id == id);
    }
};

#endif