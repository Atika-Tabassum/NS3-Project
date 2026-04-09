#include "ns3/applications-module.h"
#include "ns3/core-module.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/internet-module.h"
#include "ns3/lr-wpan-module.h"
#include "ns3/mobility-module.h"
#include "ns3/network-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/sixlowpan-module.h"
#include "ns3/ipv6-static-routing-helper.h"
#include "ns3/rtt-estimator-ph.h"

#include <fstream>
#include <string>
#include <sys/stat.h>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE ("PeakHopper802154Mobile");

int main (int argc, char *argv[])
{
  // ── Parameters ───────────────────────────────────────────────────────────
  uint32_t    nNodes      = 60;
  uint32_t    nFlows      = 10;
  uint32_t    pktPerSec   = 100;
  uint32_t    coverage    = 1;
  double      simTime     = 200.0;
  uint32_t    seed        = 12345;
  uint32_t    payloadSize = 64;     // fits 802.15.4 127-byte MTU
  double      txRange     = 30.0;   // 802.15.4 indoor range
  std::string varyParam   = "nodes";
  int         paramValue  = 60;

  CommandLine cmd (__FILE__);
  cmd.AddValue ("nNodes",     "Number of wireless nodes",      nNodes);
  cmd.AddValue ("nFlows",     "Number of TCP flows",           nFlows);
  cmd.AddValue ("pps",        "Packets per second per flow",   pktPerSec);
  cmd.AddValue ("coverage",   "Coverage multiplier (1-5)",     coverage);
  cmd.AddValue ("varyParam",  "Which parameter is swept",      varyParam);
  cmd.AddValue ("paramValue", "Concrete value of swept param", paramValue);
  cmd.AddValue ("seed",       "RNG seed",                      seed);
  cmd.Parse (argc, argv);

  mkdir ("scratch/output", 0755);

  double   areaSide = txRange * (double)coverage;
  uint64_t maxBytes = (uint64_t)pktPerSec * payloadSize * (uint64_t)simTime;

  RngSeedManager::SetSeed (seed);
  RngSeedManager::SetRun  (1);

  Config::SetDefault ("ns3::TcpL4Protocol::SocketType",
                      StringValue ("ns3::TcpNewReno"));
  // Config::SetDefault("ns3::TcpL4Protocol::RttEstimatorType",
  //          TypeIdValue(RttMeanDeviation::GetTypeId()));                 
  Config::SetDefault ("ns3::TcpL4Protocol::RttEstimatorType",
                      TypeIdValue (RttPeakHopper::GetTypeId ()));
  Config::SetDefault ("ns3::RttPeakHopper::Fader",             UintegerValue (16));
  Config::SetDefault ("ns3::RttPeakHopper::UseWeightedMedian", BooleanValue (true));
  Config::SetDefault ("ns3::TcpSocket::SegmentSize", UintegerValue (payloadSize));
  Config::SetDefault ("ns3::TcpSocket::InitialCwnd", UintegerValue (2));

  std::cout << "\n" << std::string(60, '=') << "\n"
            << "802.15.4 MOBILE — LrWpan+6LoWPAN+IPv6+PeakHopper\n"
            << std::string(60, '=') << "\n"
            << "Nodes:    " << nNodes     << "\n"
            << "Flows:    " << nFlows     << "\n"
            << "PPS:      " << pktPerSec  << "\n"
            << "Coverage: " << coverage   << "x (area=" << areaSide << " m)\n"
            << "MaxBytes: " << maxBytes   << " B/flow\n"
            << "TxRange:  " << txRange    << " m\n"
            << std::string(60, '=') << "\n";

  // ── Node containers ──────────────────────────────────────────────────────
  NodeContainer wireless; wireless.Create (nNodes);
  NodeContainer gateway;  gateway.Create (1);
  NodeContainer sink;     sink.Create (1);

  LrWpanHelper lrWpan;
  lrWpan.SetPropagationDelayModel ("ns3::ConstantSpeedPropagationDelayModel");
  lrWpan.AddPropagationLossModel  ("ns3::RangePropagationLossModel",
                                    "MaxRange", DoubleValue (txRange));

  NodeContainer wpanGroup (wireless, gateway);
  NetDeviceContainer lrDevices = lrWpan.Install (wpanGroup);
  lrWpan.CreateAssociatedPan (lrDevices, 0x0001);

  SixLowPanHelper sixlowpan;
  NetDeviceContainer sixDevices = sixlowpan.Install (lrDevices);

  std::cout << "✓ LrWpan + 6LoWPAN installed (PAN 0x0001)\n";

  MobilityHelper mobility;
  Ptr<RandomRectanglePositionAllocator> posAlloc =
      CreateObject<RandomRectanglePositionAllocator> ();
  Ptr<UniformRandomVariable> xRv = CreateObject<UniformRandomVariable> ();
  xRv->SetAttribute ("Min", DoubleValue (0.0));
  xRv->SetAttribute ("Max", DoubleValue (areaSide));
  Ptr<UniformRandomVariable> yRv = CreateObject<UniformRandomVariable> ();
  yRv->SetAttribute ("Min", DoubleValue (0.0));
  yRv->SetAttribute ("Max", DoubleValue (areaSide));
  posAlloc->SetAttribute ("X", PointerValue (xRv));
  posAlloc->SetAttribute ("Y", PointerValue (yRv));

  mobility.SetPositionAllocator (posAlloc);
  
  std::string speedString;
  if (varyParam == "speed")
    {
      double speed = static_cast<double> (paramValue);
      speedString = "ns3::ConstantRandomVariable[Constant=" + std::to_string (speed) + "]";
      std::cout << "  [Speed sweep: " << speed << " m/s]\n";
    }
  else
    {
      speedString = "ns3::UniformRandomVariable[Min=0.5|Max=2.0]";
    }

  mobility.SetMobilityModel (
      "ns3::RandomWaypointMobilityModel",
      "Speed",  StringValue (speedString),
      "Pause",  StringValue ("ns3::ConstantRandomVariable[Constant=5.0]"),
      "PositionAllocator", PointerValue (posAlloc));
  mobility.Install (wireless);

  MobilityHelper gwMob;
  Ptr<ListPositionAllocator> gwPos = CreateObject<ListPositionAllocator> ();
  gwPos->Add (Vector (areaSide / 2.0, areaSide / 2.0, 0.0));
  gwMob.SetPositionAllocator (gwPos);
  gwMob.SetMobilityModel ("ns3::ConstantPositionMobilityModel");
  gwMob.Install (gateway);

  MobilityHelper sinkMob;
  Ptr<ListPositionAllocator> sinkPos = CreateObject<ListPositionAllocator> ();
  sinkPos->Add (Vector (-1000.0, -1000.0, 0.0));
  sinkMob.SetPositionAllocator (sinkPos);
  sinkMob.SetMobilityModel ("ns3::ConstantPositionMobilityModel");
  sinkMob.Install (sink);

  if (varyParam == "speed")
    std::cout << "✓ RandomWaypoint mobility (" << paramValue << " m/s, 5 s pause)\n";
  else
    std::cout << "✓ RandomWaypoint mobility (0.5-2.0 m/s, 5 s pause)\n";

  InternetStackHelper internet;
  internet.Install (wpanGroup);
  internet.Install (sink);

  Ipv6AddressHelper ipv6;
  ipv6.SetBase (Ipv6Address ("2001:db8::"), Ipv6Prefix (64));
  Ipv6InterfaceContainer ifaces = ipv6.Assign (sixDevices);
  for (uint32_t i = 0; i < ifaces.GetN (); ++i)
    ifaces.SetForwarding (i, true);

  PointToPointHelper p2p;
  p2p.SetDeviceAttribute  ("DataRate", StringValue ("250Kbps"));
  p2p.SetChannelAttribute ("Delay",    StringValue ("2ms"));
  p2p.SetQueue ("ns3::DropTailQueue", "MaxSize", StringValue ("20p"));
  NetDeviceContainer p2pDevs = p2p.Install (gateway.Get (0), sink.Get (0));

  Ipv6AddressHelper ipv6p2p;
  ipv6p2p.SetBase (Ipv6Address ("2001:db9::"), Ipv6Prefix (64));
  Ipv6InterfaceContainer p2pIfaces = ipv6p2p.Assign (p2pDevs);
  p2pIfaces.SetForwarding (0, true);
  p2pIfaces.SetForwarding (1, true);

  Ipv6Address sinkAddr = p2pIfaces.GetAddress (1, 1);
  if (sinkAddr == Ipv6Address::GetZero ())
    sinkAddr = p2pIfaces.GetAddress (1, 0);

  std::cout << "✓ P2P bottleneck (250 kbps, 2ms) — same rate as 802.15.4\n";

  Ipv6StaticRoutingHelper staticRouting;

  Ipv6Address gwWpanAddr = ifaces.GetAddress (nNodes, 1);
  if (gwWpanAddr == Ipv6Address::GetZero ())
    gwWpanAddr = ifaces.GetAddress (nNodes, 0);

  for (uint32_t i = 0; i < nNodes; ++i)
    {
      Ptr<Ipv6StaticRouting> sr =
          staticRouting.GetStaticRouting (wireless.Get (i)->GetObject<Ipv6> ());
      if (sr)
        sr->SetDefaultRoute (gwWpanAddr, ifaces.GetInterfaceIndex (i));
    }

  Ipv6Address gwP2pAddr = p2pIfaces.GetAddress (0, 1);
  if (gwP2pAddr == Ipv6Address::GetZero ())
    gwP2pAddr = p2pIfaces.GetAddress (0, 0);

  Ptr<Ipv6StaticRouting> sinkSr =
      staticRouting.GetStaticRouting (sink.Get (0)->GetObject<Ipv6> ());
  if (sinkSr)
    sinkSr->SetDefaultRoute (gwP2pAddr, p2pIfaces.GetInterfaceIndex (1));

  std::cout << "✓ IPv6 static routing configured\n";

  const uint16_t BASE_PORT  = 9000;
  const double   WARMUP     = 30.0;

  std::cout << "\nSetting up " << nFlows << " TCP flows...\n";

  for (uint32_t i = 0; i < nFlows; ++i)
    {
      uint16_t port   = BASE_PORT + (uint16_t)i;
      uint32_t srcIdx = i % nNodes;

      PacketSinkHelper sinkHelper (
          "ns3::TcpSocketFactory",
          Inet6SocketAddress (Ipv6Address::GetAny (), port));
      ApplicationContainer sinkApp = sinkHelper.Install (sink.Get (0));
      sinkApp.Start (Seconds (1.0));
      sinkApp.Stop  (Seconds (simTime + 5.0));

      BulkSendHelper bulk (
          "ns3::TcpSocketFactory",
          Inet6SocketAddress (sinkAddr, port));
      bulk.SetAttribute ("SendSize", UintegerValue (payloadSize));
      bulk.SetAttribute ("MaxBytes", UintegerValue (maxBytes));
      ApplicationContainer srcApp = bulk.Install (wireless.Get (srcIdx));
      srcApp.Start (Seconds (WARMUP + i * 0.5));
      srcApp.Stop  (Seconds (simTime));

      if (i < 3)
        std::cout << "  Flow " << i << ": node " << srcIdx
                  << " -> sink (" << sinkAddr << ":" << port << ")\n";
    }
  if (nFlows > 3)
    std::cout << "  ... (" << (nFlows - 3) << " more flows)\n";

  FlowMonitorHelper flowHelper;
  Ptr<FlowMonitor> monitor = flowHelper.InstallAll ();

  std::cout << "\nStarting simulation (" << simTime
            << " s, " << WARMUP << " s warm-up)...\n";

  Simulator::Stop (Seconds (simTime + 5.0));
  Simulator::Run  ();

  monitor->CheckForLostPackets ();
  auto stats = monitor->GetFlowStats ();

  uint64_t totalTx = 0, totalRx = 0;
  uint64_t totalTxBytes = 0, totalRxBytes = 0;
  double   totalDelay = 0.0, totalThroughput = 0.0;
  uint32_t activeFlows = 0;

  for (auto &kv : stats)
    {
      totalTx      += kv.second.txPackets;
      totalTxBytes += kv.second.txBytes;
      if (kv.second.rxPackets > 0)
        {
          totalRx      += kv.second.rxPackets;
          totalRxBytes += kv.second.rxBytes;
          totalDelay   += kv.second.delaySum.GetSeconds ();
          activeFlows++;
          double dur = (kv.second.timeLastRxPacket
                        - kv.second.timeFirstTxPacket).GetSeconds ();
          if (dur > 0)
            totalThroughput += (kv.second.rxBytes * 8.0) / dur / 1e3; // kbps
        }
    }

  double pdr        = (totalTx > 0) ? (double)totalRx / totalTx : 0.0;
  double dropRatio  = (totalTx > 0) ? (double)(totalTx - totalRx) / totalTx : 0.0;
  double avgDelay   = (totalRx > 0) ? totalDelay / totalRx : 0.0;
  double avgTp      = (activeFlows > 0) ? totalThroughput / activeFlows : 0.0;

  const double E_TX_PER_BYTE  = (0.0174 * 3.3) / (250000.0 / 8.0);  // J/byte
  const double E_RX_PER_BYTE  = (0.0188 * 3.3) / (250000.0 / 8.0);  // J/byte
  const double IDLE_POWER_W   =  0.000426 * 3.3;                      // W

  double txEnergy   = E_TX_PER_BYTE * (double)totalTxBytes;
  double rxEnergy   = E_RX_PER_BYTE * (double)totalRxBytes;
  double idleEnergy = IDLE_POWER_W  * simTime * nNodes;
  double totalEnergy     = txEnergy + rxEnergy + idleEnergy;
  double avgEnergyPerNode = totalEnergy / nNodes;

  std::cout << "\n" << std::string(60, '=') << "\n"
            << "RESULTS\n"
            << std::string(60, '=') << "\n"
            << "Active flows:      " << activeFlows << "/" << nFlows  << "\n"
            << "TX packets:        " << totalTx                        << "\n"
            << "RX packets:        " << totalRx                        << "\n"
            << "PDR:               " << pdr * 100.0 << " %\n"
            << "Drop ratio:        " << dropRatio * 100.0 << " %\n"
            << "Avg delay:         " << avgDelay * 1000.0 << " ms\n"
            << "Avg throughput:    " << avgTp << " kbps\n"
            << "Avg energy/node:   " << avgEnergyPerNode << " J\n"
            << "  (tx=" << txEnergy << " J  rx=" << rxEnergy
            << " J  idle=" << idleEnergy << " J)\n"
            << std::string(60, '=') << "\n";

  std::cout << "ENERGY_PER_NODE:" << avgEnergyPerNode << "\n";

  std::string energyFile = "scratch/output/aodv-simulation_" + varyParam
                           + "_" + std::to_string (paramValue) + "_154.energy";
  std::ofstream ef (energyFile);
  ef << avgEnergyPerNode << "\n";
  ef.close ();

  std::string xmlFile = "scratch/output/aodv-simulation_" + varyParam
                        + "_" + std::to_string (paramValue) + "_154.xml";
  monitor->SerializeToXmlFile (xmlFile, true, true);
  std::cout << "XML: " << xmlFile << "\n";

  Simulator::Destroy ();
  return 0;
}
