#include <fstream>
#include <iostream>
#include <string>
#include <cstdlib>


#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/aodv-module.h"
#include "ns3/applications-module.h"
#include "ns3/yans-wifi-helper.h"
#include "ns3/flow-monitor-helper.h"
#include "ns3/energy-module.h"
#include "ns3/wifi-radio-energy-model-helper.h"
#include "ns3/rtt-estimator-ph.h"


using namespace ns3;
using namespace ns3::energy;


NS_LOG_COMPONENT_DEFINE ("PeakHopperSimulation");


class RoutingExperiment
{
public:
 RoutingExperiment ();
 void CommandSetup (int argc, char **argv);
 void Run ();


private:
 uint16_t  m_port;
 uint32_t  m_packetSize;
 double    m_totalTime;
 double    m_txRange;
 int       m_nNodes;
 int       m_nFlows;
 int       m_nPPS;
 int       m_coverageMult;


 std::string m_varyParam;
 int         m_paramValue;
};


RoutingExperiment::RoutingExperiment ()
 : m_port (9),
   m_packetSize (1024),
   m_totalTime (100.0),
   m_txRange (250.0),
   m_nNodes (60),
   m_nFlows (10),
   m_nPPS (100),
   m_coverageMult (1),
   m_varyParam ("nodes"),
   m_paramValue (60)
{
}


void RoutingExperiment::CommandSetup (int argc, char **argv)
{
 CommandLine cmd;
 cmd.AddValue ("nNodes",     "Number of nodes",       m_nNodes);
 cmd.AddValue ("nFlows",     "Number of flows",       m_nFlows);
 cmd.AddValue ("pps",        "Packets per second",    m_nPPS);
 cmd.AddValue ("coverage",   "Coverage multiplier",   m_coverageMult);
 cmd.AddValue ("varyParam",  "Parameter being varied", m_varyParam);
 cmd.AddValue ("paramValue", "Value of the parameter", m_paramValue);
 cmd.Parse (argc, argv);
}


void RoutingExperiment::Run ()
{
 Config::SetDefault ("ns3::TcpL4Protocol::SocketType", StringValue ("ns3::TcpNewReno"));
 Config::SetDefault ("ns3::TcpL4Protocol::RttEstimatorType", TypeIdValue (RttPeakHopper::GetTypeId ()));
 Config::SetDefault ("ns3::RttPeakHopper::Fader", UintegerValue (16));
 Config::SetDefault ("ns3::RttPeakHopper::BoosterMax", DoubleValue (1.0));
 Config::SetDefault ("ns3::RttPeakHopper::UseWeightedMedian", BooleanValue (true));
 Config::SetDefault ("ns3::RttPeakHopper::WmWindowSize", UintegerValue (15));


 uint32_t rateBps = (uint32_t)m_nPPS * m_packetSize * 8;
 std::string dataRate = std::to_string(rateBps) + "bps";


 std::cout << "=== Running: " << m_varyParam << " = " << m_paramValue << " ===" << std::endl;


 NodeContainer nodes;
 nodes.Create (m_nNodes);


 MobilityHelper mobility;
 Ptr<ListPositionAllocator> posAlloc = CreateObject<ListPositionAllocator>();
 for (int i = 0; i < m_nNodes; i++) {
     double x = (double)rand() / RAND_MAX * (m_txRange * m_coverageMult);
     double y = (double)rand() / RAND_MAX * (m_txRange * m_coverageMult);
     posAlloc->Add (Vector (x, y, 0.0));
 }
 mobility.SetPositionAllocator (posAlloc);
 mobility.SetMobilityModel ("ns3::ConstantPositionMobilityModel");
 mobility.Install (nodes);


 YansWifiChannelHelper wifiChannel = YansWifiChannelHelper::Default ();
 wifiChannel.AddPropagationLoss ("ns3::RangePropagationLossModel", "MaxRange", DoubleValue (m_txRange));


 YansWifiPhyHelper wifiPhy;
 wifiPhy.SetChannel (wifiChannel.Create ());


 WifiMacHelper wifiMac;
 wifiMac.SetType ("ns3::AdhocWifiMac");


 WifiHelper wifi;
 wifi.SetStandard (WIFI_STANDARD_80211b);
 NetDeviceContainer devices = wifi.Install (wifiPhy, wifiMac, nodes);


 BasicEnergySourceHelper energySrcHelper;
 energySrcHelper.Set ("BasicEnergySourceInitialEnergyJ", DoubleValue (100.0));
 EnergySourceContainer energySources = energySrcHelper.Install (nodes);


 WifiRadioEnergyModelHelper radioHelper;
 radioHelper.Set ("TxCurrentA", DoubleValue (0.0174));
 radioHelper.Set ("RxCurrentA", DoubleValue (0.0188));
 radioHelper.Set ("IdleCurrentA", DoubleValue (0.000426));
 radioHelper.Install (devices, energySources);


 AodvHelper aodv;
 InternetStackHelper internet;
 internet.SetRoutingHelper (aodv);
 internet.Install (nodes);


 Ipv4AddressHelper address;
 address.SetBase ("10.1.1.0", "255.255.255.0");
 Ipv4InterfaceContainer interfaces = address.Assign (devices);


 PacketSinkHelper sinkHelper ("ns3::TcpSocketFactory",
                              InetSocketAddress (Ipv4Address::GetAny (), m_port));


 OnOffHelper onoff ("ns3::TcpSocketFactory", Address ());
 onoff.SetAttribute ("OnTime",      StringValue ("ns3::ConstantRandomVariable[Constant=1.0]"));
 onoff.SetAttribute ("OffTime",     StringValue ("ns3::ConstantRandomVariable[Constant=0.0]"));
 onoff.SetAttribute ("DataRate",    StringValue (dataRate));
 onoff.SetAttribute ("PacketSize",  UintegerValue (m_packetSize));


 for (int i = 0; i < m_nFlows; i++) {
     uint32_t rxIdx = i % m_nNodes;
     uint32_t txIdx = (i + (m_nNodes / 2)) % m_nNodes;


     ApplicationContainer sinkApp = sinkHelper.Install (nodes.Get (rxIdx));
     sinkApp.Start (Seconds (1.0));
     sinkApp.Stop  (Seconds (m_totalTime));


     AddressValue remoteAddress (InetSocketAddress (interfaces.GetAddress (rxIdx), m_port));
     onoff.SetAttribute ("Remote", remoteAddress);


     ApplicationContainer sourceApp = onoff.Install (nodes.Get (txIdx));
     sourceApp.Start (Seconds (30.0 + i * 1.0));  
     sourceApp.Stop  (Seconds (m_totalTime));
 }


 FlowMonitorHelper flowmonHelper;
 Ptr<FlowMonitor> monitor = flowmonHelper.InstallAll ();


 Simulator::Stop (Seconds (m_totalTime));
 Simulator::Run ();


 std::string xmlFile = "scratch/output/aodv-simulation_" + m_varyParam + "_" + std::to_string(m_paramValue) + ".xml";
 monitor->SerializeToXmlFile (xmlFile, true, true);


 // Energy report: average consumed J per node and sidecar file for parser.
 double totalEnergyConsumedJ = 0.0;
 for (uint32_t i = 0; i < energySources.GetN (); ++i)
 {
     Ptr<BasicEnergySource> src = DynamicCast<BasicEnergySource> (energySources.Get (i));
     if (src)
     {
         totalEnergyConsumedJ += (100.0 - src->GetRemainingEnergy ());
     }
 }
 double avgEnergyPerNodeJ = (m_nNodes > 0) ? (totalEnergyConsumedJ / m_nNodes) : 0.0;


 std::cout << "ENERGY_PER_NODE:" << avgEnergyPerNodeJ << std::endl;
 std::cout << "ENERGY_TOTAL:" << totalEnergyConsumedJ << std::endl;


 std::string energyFile = "scratch/output/aodv-simulation_" + m_varyParam + "_" + std::to_string(m_paramValue) + ".energy";
 std::ofstream ef (energyFile.c_str (), std::ios::out | std::ios::trunc);
 if (ef.is_open ())
 {
     ef << avgEnergyPerNodeJ;
     ef.close ();
 }


 Simulator::Destroy ();
}


int main (int argc, char *argv[])
{
 RngSeedManager::SetSeed (1);
 RngSeedManager::SetRun (1);


 RoutingExperiment experiment;
 experiment.CommandSetup (argc, argv);
 experiment.Run ();
 return 0;
}
