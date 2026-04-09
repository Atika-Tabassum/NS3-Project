#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/applications-module.h"
#include "ns3/traffic-control-module.h"


#include <fstream>
#include <string>
#include <cstdlib>


using namespace ns3;


NS_LOG_COMPONENT_DEFINE("Figure18");




static std::ofstream g_rttFile;
static std::ofstream g_rtoFile;




void RttTrace(Time /* old */, Time newRtt)
{
   double t = Simulator::Now().GetSeconds();
   if (t >= 15.0 && t <= 40.0)
       g_rttFile << t << "\t" << newRtt.GetSeconds() << "\n";
}


void RtoTrace(Time /* old */, Time newRto)
{
   double t = Simulator::Now().GetSeconds();
   if (t >= 15.0 && t <= 40.0)
       g_rtoFile << t << "\t" << newRto.GetSeconds() << "\n";
}




void ConnectTraces()
{
   Config::ConnectWithoutContext(
       "/NodeList/0/$ns3::TcpL4Protocol/SocketList/0/RTT",
       MakeCallback(&RttTrace));
   Config::ConnectWithoutContext(
       "/NodeList/0/$ns3::TcpL4Protocol/SocketList/0/RTO",
       MakeCallback(&RtoTrace));
}


static Ptr<PointToPointChannel> g_wcdmaChannel;


void BackgroundDelay()
{
   double d = 0.1 + (rand() % 400) / 1000.0;   // 100 – 500 ms
   g_wcdmaChannel->SetAttribute("Delay", TimeValue(MilliSeconds(d * 1000)));
   Simulator::Schedule(Seconds(0.5), &BackgroundDelay);
}


struct SpikeEntry { double dt; double delayMs; };


void ApplySpike(const std::vector<SpikeEntry>& entries, std::size_t idx)
{
   if (idx >= entries.size()) return;
   g_wcdmaChannel->SetAttribute("Delay",
       TimeValue(MilliSeconds(entries[idx].delayMs)));
   if (idx + 1 < entries.size())
       Simulator::Schedule(Seconds(entries[idx + 1].dt - entries[idx].dt), &ApplySpike, entries, idx + 1);
}


int main(int argc, char* argv[])
{
   bool usePeakHopper = false;
   bool useTimestamps  = true;
   uint32_t simTime    = 45;   // s  (capture up to 40 s comfortably)


   CommandLine cmd;
   cmd.AddValue("ph",   "Use Peak-Hopper (1) or RFC2988 (0)", usePeakHopper);
   cmd.AddValue("ts",   "Enable TCP Timestamps (1/0)",         useTimestamps);
   cmd.AddValue("time", "Simulation time (s)",                 simTime);
   cmd.Parse(argc, argv);




   if (usePeakHopper)
   {
       Config::SetDefault("ns3::TcpL4Protocol::RttEstimatorType",
           TypeIdValue(RttPeakHopper::GetTypeId()));
       Config::SetDefault("ns3::RttPeakHopper::Fader",       UintegerValue(16));
       Config::SetDefault("ns3::RttPeakHopper::BoosterMax",
           DoubleValue(useTimestamps ? 0.5 : 1.0));
   }
   else
   {
       Config::SetDefault("ns3::TcpL4Protocol::RttEstimatorType",
           TypeIdValue(RttMeanDeviation::GetTypeId()));
   }


   Config::SetDefault("ns3::TcpL4Protocol::SocketType",
       StringValue("ns3::TcpNewReno"));
   Config::SetDefault("ns3::TcpSocket::InitialCwnd",    UintegerValue(1));
   Config::SetDefault("ns3::TcpSocketBase::Timestamp",  BooleanValue(useTimestamps));


   NodeContainer nodes;
   nodes.Create(4);
   Ptr<Node> S1   = nodes.Get(0);
   Ptr<Node> R1   = nodes.Get(1);
   Ptr<Node> R2   = nodes.Get(2);
   Ptr<Node> Dest = nodes.Get(3);


   PointToPointHelper wired;
   wired.SetDeviceAttribute("DataRate",    StringValue("10Mbps"));
   wired.SetChannelAttribute("Delay",      StringValue("10ms"));
   NetDeviceContainer devL1 = wired.Install(S1, R1);
   NetDeviceContainer devL2 = wired.Install(R1, R2);


   PointToPointHelper bottleneck;
   bottleneck.SetDeviceAttribute("DataRate",  StringValue("384kbps"));
   bottleneck.SetChannelAttribute("Delay",    StringValue("100ms"));
   NetDeviceContainer devLB = bottleneck.Install(R2, Dest);


   InternetStackHelper stack;
   stack.InstallAll();


   TrafficControlHelper tch;
   tch.SetRootQueueDisc("ns3::FifoQueueDisc",
       "MaxSize", QueueSizeValue(QueueSize("10KB")));
   tch.Install(devLB.Get(0));




   Ipv4AddressHelper addr;


   addr.SetBase("10.1.1.0", "255.255.255.252");
   addr.Assign(devL1);


   addr.SetBase("10.1.2.0", "255.255.255.252");
   addr.Assign(devL2);


   addr.SetBase("10.1.3.0", "255.255.255.252");
   Ipv4InterfaceContainer ifLB = addr.Assign(devLB);


   Ipv4GlobalRoutingHelper::PopulateRoutingTables();


   g_wcdmaChannel = DynamicCast<PointToPointChannel>(devLB.Get(0)->GetChannel());


   Simulator::Schedule(Seconds(0.1), &BackgroundDelay);


   std::vector<SpikeEntry> spike1 = {
       {21.0,  200},  
       {21.0, 2500}, 
       {21.5, 2200},
       {22.0, 1900},
       {22.5, 1600},
       {23.0, 1300},
       {23.5, 1100},
       {24.0,  900},
       {24.5,  800},
       {25.0,  700},
       {25.5,  600},
       {26.0,  500},
       {26.5,  400},
       {27.0,  300},
       {27.5,  200},
   };


   // Spike 2 at t=28 s  (rises to ~2.0 s)
   std::vector<SpikeEntry> spike2 = {
       {28.0,  200},
       {28.0, 2000},
       {28.5, 1800},
       {29.0, 1500},
       {29.5, 1200},
       {30.0, 1000},
       {30.5,  800},
       {31.0,  600},
       {31.5,  400},
       {32.0,  300},
       {32.5,  200},
   };


   Simulator::Schedule(Seconds(spike1[0].dt), &ApplySpike, spike1, (std::size_t)0);
   Simulator::Schedule(Seconds(spike2[0].dt), &ApplySpike, spike2, (std::size_t)0);




   uint16_t port = 8080;
   PacketSinkHelper sink("ns3::TcpSocketFactory",
       InetSocketAddress(Ipv4Address::GetAny(), port));
   sink.Install(Dest).Start(Seconds(0.0));


   BulkSendHelper source("ns3::TcpSocketFactory",
       InetSocketAddress(ifLB.GetAddress(1), port));
   source.SetAttribute("MaxBytes", UintegerValue(0));  // unlimited
   ApplicationContainer srcApp = source.Install(S1);
   srcApp.Start(Seconds(0.5));


   std::string tag = std::string("figure18_ph") + (usePeakHopper ? "1" : "0")
                   + "_ts" + (useTimestamps ? "1" : "0");


   g_rttFile.open(tag + "_rtt.dat");
   g_rtoFile.open(tag + "_rto.dat");


   g_rttFile << "# time(s)\tRTT(s)\n";
   g_rtoFile << "# time(s)\tRTO(s)\n";


   Simulator::Schedule(Seconds(0.6), &ConnectTraces);
   std::string label = std::string(usePeakHopper ? "Peak-Hopper" : "RFC2988-Timer")
                     + (useTimestamps ? ", With Timestamps" : ", Without Timestamps");
   std::cout << "Simulating: " << label << std::endl;


   Simulator::Stop(Seconds(simTime));
   Simulator::Run();
   Simulator::Destroy();


   g_rttFile.close();
   g_rtoFile.close();


   std::cout << "Output files: " << tag << "_rtt.dat  " << tag << "_rto.dat\n";
   return 0;
}
