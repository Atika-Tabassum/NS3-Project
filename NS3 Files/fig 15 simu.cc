#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
Figure 15#include "ns3/applications-module.h"
#include "ns3/traffic-control-module.h"
#include <fstream>


using namespace ns3;


NS_LOG_COMPONENT_DEFINE("Figure15");


double sumProximity = 0.0;
uint32_t numSamples = 0;


void RttRtoTrace(std::string context, Time oldVal, Time newVal)
{
   std::string path = context.substr(0, context.rfind("/"));
  
   Ptr<TcpSocketBase> socket;
   Config::MatchContainer matches = Config::LookupMatches(path);
   if (matches.GetN() > 0)
   {
       socket = DynamicCast<TcpSocketBase>(matches.Get(0));
       if (socket)
       {
           Ptr<RttEstimator> rttEst = socket->GetRttEstimator();
           Time rtt = rttEst->GetEstimate();
           Time rto = rttEst->ComputeRTO(MilliSeconds(1));
          
           if (rtt.GetSeconds() > 0)
           {
               double P = rto.GetSeconds() / rtt.GetSeconds();
               sumProximity += P;
               numSamples++;
           }
       }
   }
}


void ChangeDelay(Ptr<PointToPointChannel> channel)
{
   double newDelay = 100 + (rand() % 2000);
   channel->SetAttribute("Delay", TimeValue(MilliSeconds(newDelay)));
   Simulator::Schedule(Seconds(0.5), &ChangeDelay, channel);
}


int main(int argc, char *argv[])
{
   // Command line parameters
   bool usePeakHopper = false;
   bool useTimestamps = true;
   uint32_t bottleneckRate = 384;  // kbps
   uint32_t simTime = 80;          // seconds (use 400 for full run)


   CommandLine cmd;
   cmd.AddValue("ph", "Use Peak-Hopper (1) or RFC2988 (0)", usePeakHopper);
   cmd.AddValue("ts", "Enable timestamps", useTimestamps);
   cmd.AddValue("rate", "Bottleneck rate (64 or 384)", bottleneckRate);
   cmd.AddValue("time", "Simulation time", simTime);
   cmd.Parse(argc, argv);


   if (usePeakHopper)
   {
       Config::SetDefault("ns3::TcpL4Protocol::RttEstimatorType", TypeIdValue(RttPeakHopper::GetTypeId()));
       Config::SetDefault("ns3::RttPeakHopper::Fader", UintegerValue(16));
       Config::SetDefault("ns3::RttPeakHopper::BoosterMax",
           DoubleValue(useTimestamps ? 0.5 : 1.0));
   }
   else
   {
       Config::SetDefault("ns3::TcpL4Protocol::RttEstimatorType", TypeIdValue(RttMeanDeviation::GetTypeId()));
   }


   Config::SetDefault("ns3::TcpL4Protocol::SocketType", StringValue("ns3::TcpNewReno"));
   Config::SetDefault("ns3::TcpSocket::InitialCwnd", UintegerValue(1));
   Config::SetDefault("ns3::TcpSocketBase::Timestamp", BooleanValue(useTimestamps));


   NodeContainer nodes;
   nodes.Create(4);
   Ptr<Node> S1 = nodes.Get(0);
   Ptr<Node> R1 = nodes.Get(1);
   Ptr<Node> R2 = nodes.Get(2);
   Ptr<Node> Dest = nodes.Get(3);


   PointToPointHelper wired;
   wired.SetDeviceAttribute("DataRate", StringValue("10Mbps"));
   wired.SetChannelAttribute("Delay", StringValue("10ms"));
   wired.Install(S1, R1);
   wired.Install(R1, R2);


   PointToPointHelper bottleneck;
   bottleneck.SetDeviceAttribute("DataRate", StringValue(std::to_string(bottleneckRate) + "kbps"));
   bottleneck.SetChannelAttribute("Delay", StringValue("100ms"));
   NetDeviceContainer devLB = bottleneck.Install(R2, Dest);


   InternetStackHelper stack;
   stack.InstallAll();


   Ptr<PointToPointChannel> channel =
       DynamicCast<PointToPointChannel>(devLB.Get(0)->GetChannel());
   Simulator::Schedule(Seconds(0.1), &ChangeDelay, channel);


   TrafficControlHelper tch;
   tch.SetRootQueueDisc("ns3::FifoQueueDisc", "MaxSize", QueueSizeValue(QueueSize("10KB")));
   tch.Install(devLB.Get(0));


   Ipv4AddressHelper address;
   address.SetBase("10.1.1.0", "255.255.255.252");
   address.Assign(wired.Install(S1, R1));
   address.SetBase("10.1.2.0", "255.255.255.252");
   address.Assign(wired.Install(R1, R2));
   address.SetBase("10.1.3.0", "255.255.255.252");
   Ipv4InterfaceContainer ifLB = address.Assign(devLB);


   Ipv4GlobalRoutingHelper::PopulateRoutingTables();


   uint16_t port = 8080;
   PacketSinkHelper sink("ns3::TcpSocketFactory", InetSocketAddress(Ipv4Address::GetAny(), port));
   sink.Install(Dest).Start(Seconds(0.0));


   BulkSendHelper source("ns3::TcpSocketFactory", InetSocketAddress(ifLB.GetAddress(1), port));
   source.SetAttribute("MaxBytes", UintegerValue(0));
   source.Install(S1).Start(Seconds(0.0));


   Simulator::Schedule(Seconds(0.01), []() {
       Config::Connect("/NodeList/0/$ns3::TcpL4Protocol/SocketList/0/RTT",
                      MakeCallback(&RttRtoTrace));
   });


   // Run simulation
   std::cout << "Running: " << (usePeakHopper ? "Peak-Hopper" : "RFC2988")
             << ", Timestamps=" << (useTimestamps ? "ON" : "OFF")
             << ", Rate=" << bottleneckRate << "kbps" << std::endl;


   Simulator::Stop(Seconds(simTime));
   Simulator::Run();
   Simulator::Destroy();


   double meanP = (numSamples > 0) ? (sumProximity / numSamples) : 0.0;
  
   std::cout << "========================================" << std::endl;
   std::cout << "Mean Proximity (P): " << meanP << std::endl;
   std::cout << "Samples: " << numSamples << std::endl;
   std::cout << "========================================" << std::endl;


   return 0;
}


// ./ns3 run "figure15 --ph=0 --ts=0 --rate=64"    # RFC2988, No TS, 64k
