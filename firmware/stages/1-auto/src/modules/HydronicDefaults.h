#pragma once
// Strong implementation of NodeDB's factory-default hook. Never overwrite saved settings.
void variantDefaultConfig()
{
    config.device.role = meshtastic_Config_DeviceConfig_Role_CLIENT_MUTE;
    config.device.rebroadcast_mode = meshtastic_Config_DeviceConfig_RebroadcastMode_NONE;
    config.lora.region = meshtastic_Config_LoRaConfig_RegionCode_RU;
    config.lora.use_preset = true;
    config.lora.modem_preset = meshtastic_Config_LoRaConfig_ModemPreset_MEDIUM_FAST;
    config.lora.channel_num = 1;
    config.lora.override_frequency = 868.825f;
    config.lora.hop_limit = 7;
    config.lora.tx_power = 20;
    config.lora.tx_enabled = true;
    config.lora.sx126x_rx_boosted_gain = true;
    config.lora.override_duty_cycle = false;
    config.display.screen_on_secs = 60;
}
