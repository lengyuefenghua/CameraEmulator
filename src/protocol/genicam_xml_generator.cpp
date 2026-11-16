#include "protocol/genicam_xml_generator.hpp"

#include <algorithm>
#include <map>
#include <sstream>
#include <string_view>

namespace camera::protocol {
namespace {

std::string access_name(core::RegisterAccess access) {
    switch (access) {
    case core::RegisterAccess::ReadOnly: return "RO";
    case core::RegisterAccess::ReadWrite: return "RW";
    case core::RegisterAccess::WriteOnly: return "WO";
    }
    return "RO";
}

std::string hex_address(std::uint32_t address) {
    std::ostringstream out;
    out << "0x" << std::hex << address;
    return out.str();
}

std::string escape(std::string_view text) {
    std::string result;
    result.reserve(text.size());
    for (const char ch : text) {
        switch (ch) {
        case '&': result += "&amp;"; break;
        case '<': result += "&lt;"; break;
        case '>': result += "&gt;"; break;
        case '"': result += "&quot;"; break;
        case '\'': result += "&apos;"; break;
        default: result += ch; break;
        }
    }
    return result;
}

// GenICam 的 ModelName 属性只接受 [A-Za-z][0-9A-Za-z_]*，用户型号（如 vc-640）需要投影时规范化。
std::string model_name(std::string value) {
    for (auto& character : value) {
        const auto valid = (character >= '0' && character <= '9') || (character >= 'A' && character <= 'Z') ||
                           (character >= 'a' && character <= 'z') || character == '_';
        if (!valid) character = '_';
    }
    if (value.empty() || !((value.front() >= 'A' && value.front() <= 'Z') ||
                           (value.front() >= 'a' && value.front() <= 'z'))) {
        value.insert(value.begin(), 'M');
    }
    return value;
}

const core::RegisterSpec* find_register(const core::RegisterMap& map, std::uint32_t address) {
    for (const auto& item : map.registers()) {
        if (item.address == address) return &item;
    }
    return nullptr;
}

void emit_category(std::ostringstream& xml, std::string_view name,
                   const std::vector<const core::FeatureSpec*>& features) {
    xml << "  <Category Name=\"" << name << "\" NameSpace=\"Standard\">\n";
    for (const auto* feature : features) {
        xml << "    <pFeature>" << escape(feature->name) << "</pFeature>\n";
    }
    xml << "  </Category>\n";
}

void emit_register(std::ostringstream& xml, const core::RegisterSpec& reg,
                   std::string_view nodeName, bool asString) {
    const auto kind = asString ? "StringReg" : "IntReg";
    const auto registerNodeName = std::string(nodeName).ends_with("Register")
        ? std::string(nodeName) : std::string(nodeName) + "Register";
    xml << "  <" << kind << " Name=\"" << escape(registerNodeName) << "\" NameSpace=\"Custom\">\n"
        << "    <Address>" << hex_address(reg.address) << "</Address>\n"
        << "    <Length>" << reg.length << "</Length>\n"
        << "    <AccessMode>" << access_name(reg.access) << "</AccessMode>\n"
        << "    <pPort>Device</pPort>\n";
    if (!asString) {
        xml << "    <Sign>Unsigned</Sign>\n"
            << "    <Endianess>BigEndian</Endianess>\n";
    }
    xml << "  </" << kind << ">\n";
}

// 同一地址只生成一个寄存器节点，多个特性共享同一个 pValue，避免“同址双节点”。
std::string ensure_register_node(std::ostringstream& xml, const core::RegisterMap& map,
                                 const core::FeatureSpec& feature, std::string nodeName, bool asString,
                                 std::map<std::uint32_t, std::string>& nodes) {
    if (!nodeName.ends_with("Register")) nodeName += "Register";
    const auto existing = nodes.find(feature.address);
    if (existing != nodes.end()) return existing->second;
    if (const auto* reg = find_register(map, feature.address)) {
        emit_register(xml, *reg, nodeName, asString);
        nodes[feature.address] = nodeName;
    }
    return nodeName;
}

void emit_feature(std::ostringstream& xml, const core::FeatureSpec& feature, const core::RegisterMap& map,
                  std::map<std::uint32_t, std::string>& nodes) {
    const auto name = escape(feature.name);
    if (feature.kind == core::FeatureKind::String) {
        const auto registerName = ensure_register_node(xml, map, feature, feature.name, true, nodes);
        xml << "  <String Name=\"" << name << "\" NameSpace=\"Standard\">\n"
            << "    <DisplayName>" << escape(feature.displayName) << "</DisplayName>\n"
            << "    <pValue>" << registerName << "</pValue>\n"
            << "  </String>\n";
        return;
    }

    const char* nodeType = "Integer";
    switch (feature.kind) {
    case core::FeatureKind::Enumeration: nodeType = "Enumeration"; break;
    case core::FeatureKind::Command: nodeType = "Command"; break;
    case core::FeatureKind::Boolean: nodeType = "Boolean"; break;
    default: break;
    }
    const auto registerName = ensure_register_node(
        xml, map, feature,
        feature.name,
        false, nodes);
    xml << "  <" << nodeType << " Name=\"" << name << "\" NameSpace=\"Standard\">\n"
        << "    <DisplayName>" << escape(feature.displayName) << "</DisplayName>\n";
    if (!feature.description.empty()) xml << "    <Description>" << escape(feature.description) << "</Description>\n";
    if (feature.kind == core::FeatureKind::Enumeration) {
        for (const auto& entry : feature.enumEntries) {
            xml << "    <EnumEntry Name=\"" << escape(entry.name) << "\" NameSpace=\"Standard\">\n"
                << "      <Value>" << entry.value << "</Value>\n"
                << "    </EnumEntry>\n";
        }
    }
    if (feature.kind == core::FeatureKind::Command) {
        xml << "    <pValue>" << registerName << "</pValue>\n"
            << "    <CommandValue>" << feature.commandValue << "</CommandValue>\n"
            << "  </Command>\n";
        return;
    }
    xml << "    <pValue>" << registerName << "</pValue>\n";
    if (feature.kind == core::FeatureKind::Integer) {
        xml << "    <Min>" << feature.minimum << "</Min>\n"
            << "    <Max>" << feature.maximum << "</Max>\n"
            << "    <Inc>" << feature.increment << "</Inc>\n";
    }
    xml << "  </" << nodeType << ">\n";
}

} // namespace

std::string GenicamXmlGenerator::generate(const core::RegisterMap& registerMap) {
    std::ostringstream xml;
    const auto& config = registerMap.config();
    xml << "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
        << "<RegisterDescription ModelName=\"" << escape(model_name(config.model)) << "\" VendorName=\""
        << escape(config.vendor) << "\" StandardNameSpace=\"None\" SchemaMajorVersion=\"1\""
        << " SchemaMinorVersion=\"1\" SchemaSubMinorVersion=\"0\" MajorVersion=\"1\""
        << " MinorVersion=\"0\" SubMinorVersion=\"0\" ToolTip=\"GigE Vision camera simulator\""
        << " ProductGuid=\"00000000-0000-0000-0000-000000000001\""
        << " VersionGuid=\"00000000-0000-0000-0000-000000000001\""
        << " xmlns=\"http://www.genicam.org/GenApi/Version_1_1\""
        << " xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\""
        << " xsi:schemaLocation=\"http://www.genicam.org/GenApi/Version_1_1 GenApiSchema.xsd\">\n";

    std::vector<const core::FeatureSpec*> device;
    std::vector<const core::FeatureSpec*> image;
    std::vector<const core::FeatureSpec*> acquisition;
    std::vector<const core::FeatureSpec*> transport;
    for (const auto& feature : registerMap.features()) {
        auto* target = &device;
        if (feature.category == "ImageFormatControl") target = &image;
        else if (feature.category == "AcquisitionControl") target = &acquisition;
        else if (feature.category == "TransportLayerControl") target = &transport;
        target->push_back(&feature);
    }

    xml << "  <Category Name=\"Root\" NameSpace=\"Standard\">\n"
        << "    <pFeature>DeviceControl</pFeature>\n"
        << "    <pFeature>ImageFormatControl</pFeature>\n"
        << "    <pFeature>AcquisitionControl</pFeature>\n"
        << "    <pFeature>TransportLayerControl</pFeature>\n"
        << "  </Category>\n";
    emit_category(xml, "DeviceControl", device);
    emit_category(xml, "ImageFormatControl", image);
    emit_category(xml, "AcquisitionControl", acquisition);
    emit_category(xml, "TransportLayerControl", transport);

    std::map<std::uint32_t, std::string> registerNodes;
    for (const auto& feature : registerMap.features()) emit_feature(xml, feature, registerMap, registerNodes);
    xml << "  <Port Name=\"Device\" NameSpace=\"Standard\"/>\n"
        << "</RegisterDescription>\n";
    return xml.str();
}

} // namespace camera::protocol
