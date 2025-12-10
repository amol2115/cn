#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/applications-module.h"
#include "ns3/seq-ts-header.h" 
#include <set>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("ShortSR");

// --- 1. SENDER APP (Selective Repeat Logic) ---
class SenderApp : public Application {
public:
    Ptr<Socket> m_socket;
    Address m_dest;
    uint32_t m_base = 0;      // Window start
    uint32_t m_nextSeq = 0;   // Next to send
    uint32_t N = 4;           // Window Size
    std::set<uint32_t> m_acked; // Track individual ACKs
    EventId m_timer;
    bool m_timerRunning = false;

    SenderApp(Ptr<Socket> sock, Address dest) : m_socket(sock), m_dest(dest) {}

    void StartApplication() override {
        m_socket->SetRecvCallback(MakeCallback(&SenderApp::Rx, this));
        Send();
    }

    void Send() {
        while (m_nextSeq < m_base + N) {
            // Only send if we haven't already received an ACK for this specific seq
            if (m_acked.find(m_nextSeq) == m_acked.end()) {
                Ptr<Packet> p = Create<Packet>(1024);
                SeqTsHeader h; h.SetSeq(m_nextSeq);
                p->AddHeader(h);
                m_socket->SendTo(p, 0, m_dest);
                NS_LOG_INFO("Sender: Sent " << m_nextSeq);
                
                if (!m_timerRunning && m_nextSeq == m_base) {
                    m_timer = Simulator::Schedule(Seconds(1.0), &SenderApp::Timeout, this);
                    m_timerRunning = true;
                }
            }
            m_nextSeq++;
        }
    }

    void Timeout() {
        // SR Simplification: If timeout occurs, retransmit the BLOCKING packet (Base)
        NS_LOG_INFO("Timeout! Resending Base: " << m_base);
        m_nextSeq = m_base; // Reset to base to force re-check of window
        m_timerRunning = false;
        Send(); 
    }

    void Rx(Ptr<Socket> s) {
        Ptr<Packet> p = s->Recv();
        SeqTsHeader h; p->RemoveHeader(h);
        uint32_t ack = h.GetSeq();

        NS_LOG_INFO("Sender: Got ACK " << ack);
        m_acked.insert(ack); // Mark this specific packet as acked

        // Slide window ONLY if base is acked
        while (m_acked.count(m_base)) {
            m_acked.erase(m_base); // Clean up set
            m_base++;
            Simulator::Cancel(m_timer);
            m_timerRunning = false;
        }
        Send(); // Window moved, fill it up
    }
};

// --- 2. RECEIVER APP (Buffering Logic) ---
class ReceiverApp : public Application {
public:
    Ptr<Socket> m_socket;
    Address m_src;
    uint32_t m_expected = 0;
    std::set<uint32_t> m_buffer; // Buffer for out-of-order packets

    ReceiverApp(Ptr<Socket> sock, Address src) : m_socket(sock), m_src(src) {}

    void StartApplication() override {
        m_socket->SetRecvCallback(MakeCallback(&ReceiverApp::Rx, this));
    }

    void Rx(Ptr<Socket> s) {
        Address from;
        Ptr<Packet> p = s->RecvFrom(from);
        SeqTsHeader h; p->RemoveHeader(h);
        uint32_t seq = h.GetSeq();

        // Always send ACK for the specific packet received
        Ptr<Packet> ack = Create<Packet>(0);
        SeqTsHeader ackHeader; ackHeader.SetSeq(seq);
        ack->AddHeader(ackHeader);
        s->SendTo(ack, 0, from);
        NS_LOG_INFO("Receiver: Sent ACK " << seq);

        // SR Logic: Buffer and Deliver
        if (seq >= m_expected) {
            m_buffer.insert(seq);
            // Check if we can deliver contiguous packets
            while (m_buffer.count(m_expected)) {
                NS_LOG_INFO("Receiver: Delivered to App " << m_expected);
                m_buffer.erase(m_expected);
                m_expected++;
            }
        }
    }
};

// --- 3. MAIN (Standard N.C.S.I.A) ---
int main(int argc, char *argv[]) {
    LogComponentEnable("ShortSR", LOG_LEVEL_INFO);
    
    NodeContainer n; n.Create(2);
    PointToPointHelper p2p; 
    p2p.SetDeviceAttribute("DataRate", StringValue("5Mbps"));
    p2p.SetChannelAttribute("Delay", StringValue("2ms"));
    NetDeviceContainer d = p2p.Install(n);

    InternetStackHelper stack; stack.Install(n);
    Ipv4AddressHelper ipv4; ipv4.SetBase("10.1.1.0", "255.255.255.0");
    Ipv4InterfaceContainer i = ipv4.Assign(d);

    Ptr<Socket> srcSock = Socket::CreateSocket(n.Get(0), TypeId::LookupByName("ns3::UdpSocketFactory"));
    Ptr<Socket> dstSock = Socket::CreateSocket(n.Get(1), TypeId::LookupByName("ns3::UdpSocketFactory"));
    InetSocketAddress dstAddr(i.GetAddress(1), 8888);
    dstSock->Bind(dstAddr);

    Ptr<SenderApp> sender = CreateObject<SenderApp>(srcSock, dstAddr);
    n.Get(0)->AddApplication(sender);
    sender->SetStartTime(Seconds(1.0));

    Ptr<ReceiverApp> receiver = CreateObject<ReceiverApp>(dstSock, i.GetAddress(0));
    n.Get(1)->AddApplication(receiver);
    receiver->SetStartTime(Seconds(0.0));

    Simulator::Run();
    Simulator::Destroy();
    return 0;
}
