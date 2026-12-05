/*
 * File  :      FRFCFS_Buffer.h
 * Author:      Mohammed Ismail
 * Email :      ismaim22@mcmaster.ca
 *
 * Created On July 8, 2021
 */

#ifndef _FRFCFS_BUFFER_H
#define _FRFCFS_BUFFER_H

#include <vector>
#include <string>

namespace ns3
{
    enum FRFCFS_State
    {
        Ready = 0,
        NonReady,
        NeedsAction,
        Waiting
    };

    template <class TItem, class TCallback>
    class FRFCFS_Buffer
    {
    private:
        typedef FRFCFS_State (TCallback::*Callback_t)(const TItem &, FRFCFS_State);

        struct Element
        {
            TItem item;
            FRFCFS_State state;
        };

        std::vector<Element> m_buffer;

        TCallback *m_callback_owner;
        Callback_t m_check_state_callback; //called to determine the state of the elements

        int m_max_size; //maximum size of the buffer, if it is -1 the buffer will be unbounded

        // Per-cache-line FCFS ordering (stable 3b723a6). When non-zero, a demand request or a
        // back-invalidation may not be serviced ahead of an OLDER demand request or invalidation
        // to the same line (addr & m_line_mask). Data responses stay exempt so they can still
        // advance waiting transients. Zero => disabled (plain FR-FCFS).
        uint64_t m_line_mask;

    public:
        FRFCFS_Buffer(Callback_t check_state_callback, TCallback *callback_owner, int max_size = -1, uint64_t line_mask = 0)
        {
            this->m_callback_owner = callback_owner;
            this->m_check_state_callback = check_state_callback;
            this->m_max_size = max_size;
            this->m_line_mask = line_mask;
        }

        // force: admit past the size cap (messages queued ahead of a response, f5511c0; bounded by the RX buffers)
        bool pushBack(const TItem &item, FRFCFS_State state = FRFCFS_State::Ready, bool force = false)
        {
            if (!force && state != FRFCFS_State::Ready &&
                this->m_max_size != -1 &&
                (int)this->m_buffer.size() >= this->m_max_size)
                return false;

            Element element;
            element.state = state;
            element.item = item;

            this->m_buffer.push_back(element);
            return true;
        }

        bool pushFront(const TItem &item)
        {
            Element element;
            element.state = FRFCFS_State::Ready;
            element.item = item;
            this->m_buffer.insert(this->m_buffer.begin(), element);
            return true;
        }

        bool getFirstReady(TItem *out_item)
        {
            if (m_buffer.empty())
                return false;

            for (int i = 0; i < (int)m_buffer.size(); i++)
            {
                // Per-line FCFS gate (stable 3b723a6): an eviction's Own_Invalidation must not
                // leapfrog earlier-broadcast GetS/GetM to its line, and a request must not pass
                // an older one to the same line.
                if (this->m_line_mask != 0 && isOrdered(m_buffer[i].item))
                {
                    bool blocked_by_older_same_line = false;
                    for (int j = 0; j < i; j++)
                        if (isOrdered(m_buffer[j].item) &&
                            ((m_buffer[j].item.addr ^ m_buffer[i].item.addr) & this->m_line_mask) == 0)
                        {
                            blocked_by_older_same_line = true;
                            break;
                        }
                    if (blocked_by_older_same_line)
                        continue;
                }

                FRFCFS_State state = (m_buffer[i].state == FRFCFS_State::Ready) ? FRFCFS_State::Ready : 
                                     (m_callback_owner->*m_check_state_callback)(m_buffer[i].item, m_buffer[i].state);
                                     
                if (state == FRFCFS_State::Ready)
                {
                    *out_item = m_buffer[i].item;
                    m_buffer.erase(m_buffer.begin() + i);
                    return true;
                }
                else if (state == FRFCFS_State::NeedsAction)
                {
                    *out_item = m_buffer[i].item;
                    m_buffer[i].state = FRFCFS_State::Waiting;
                    return true;
                }
                else
                    m_buffer[i].state = state;
            }
            return false;
        }

        static bool isOrdered(const TItem &m) { return m.isDemandRequest() || m.isInvalidation(); }

        void setCheckStateCallback(Callback_t callback)
        {
            this->m_check_state_callback = callback;
        }
    };
}

#endif /* _FRFCFS_BUFFER_H */
