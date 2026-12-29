#pragma once
#include "HydronicCore.h"
#include "HydronicWire.h"
#include "SinglePortModule.h"
#include "MeshService.h"
#include "NodeDB.h"
#include "PowerStatus.h"
#include "graphics/Screen.h"
#include "concurrency/OSThread.h"
#include <Preferences.h>
#include <mbedtls/md.h>
#include "HydronicProvision.h"
#include "HydronicEco.h"
#include "sleep.h"
#include "target_specific.h"
#include <HWCDC.h>
#include <esp_timer.h>
#include <driver/gpio.h>
#if HYDRONIC_ROLE == 1
extern uint8_t hydronicWakeAction;
extern bool hydronicRadioReady;
#else
#include "RadioLibInterface.h"
#endif

// One pair per secondary channel. Wire format is fixed little-endian on ESP32.
// Each tag covers the message, direction and both node numbers.
class HydronicModule final : public SinglePortModule, public Observable<const UIFrameEvent *>, private concurrency::OSThread {
    static constexpr bool remote = HYDRONIC_ROLE == 1;
    enum Code : uint8_t { Start=1, Stop, Status, Starting, Running, Stopping, Stopped, Fault, Ack };
    struct Header {
        uint8_t magic[3], code;
        uint32_t id, from, to, seconds;
    };
    struct Frame { Header h; uint8_t tag[16]; };
    static_assert(sizeof(Frame)==hydronic::FRAME_BYTES, "Hydronic wire layout");
    hydronic::Cycle cycle;
    hydronic::View view;
    hydronic::PrgKey prg;
    Preferences nv;
    uint32_t peer=0, counter=0, source=0, redraw=0;
    int channel=-1, hops=-1, rssi=0;
    float snr=0;
    bool storage=false, failed=false, focus=true, ready=false;
    uint32_t lastActivity=0, lastUSB=0, lastSleep=0;
    bool dark=false, slept=false;
    esp_timer_handle_t cutoff=nullptr;
    static void cutPower(void *) { gpio_set_level(GPIO_NUM_47,0); }
    void outputOff() {
        if(remote) return;
        cutPower(nullptr);
        if(cutoff) esp_timer_stop(cutoff);
        cycle.phase=Stopped;
        digitalWrite(LED_POWER,LOW);
    }
    bool outputOn() {
        if(remote || !cutoff || esp_timer_start_once(cutoff,1800000000ULL)!=ESP_OK) return false;
        if(gpio_set_level(GPIO_NUM_47,1)!=ESP_OK) return false;
        digitalWrite(LED_POWER,HIGH);
        return true;
    }
    uint32_t me() { return nodeDB->getNodeNum(); }

    bool paired() {
        if (!storage || owner.is_licensed) return false;
        int found=-1;
        for (int i=1; i<channels.getNumChannels(); ++i) {
            auto &ch=channels.getByIndex(i);
            auto &s=ch.settings;
            if (ch.role!=meshtastic_Channel_Role_SECONDARY || strcmp(s.name,"Hydronic")) continue;
            if (found>=0 || s.uplink_enabled || s.downlink_enabled || s.psk.size!=32 ||
                !s.id || s.id==UINT32_MAX || s.id==me()) return false;
            bool different=false;
            for (unsigned j=1;j<32;++j) different |= s.psk.bytes[j]!=s.psk.bytes[0];
            if (!different) return false;
            found=i;
        }
        if (found<0) return false;
        channel=found;
        peer=channels.getByIndex(found).settings.id;
        return true;
    }

    bool tag(const Header &h, uint8_t *out) {
        auto &key=channels.getByIndex(channel).settings.psk;
        const auto *md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
        uint8_t digest[32];
        if (!md || mbedtls_md_hmac(md,key.bytes,32,reinterpret_cast<const uint8_t*>(&h),sizeof(h),digest)) return false;
        memcpy(out,digest,16);
        return true;
    }
    bool sendCode(uint8_t code,uint32_t id,uint32_t seconds=0) {
#if HYDRONIC_ROLE == 1
        if (!hydronicRadioReady) return false;
#endif
        if (!paired() || !config.lora.tx_enabled || (!remote && source!=peer)) return false;
        Frame f{{{},code,id,me(),peer,seconds},{}};
        memcpy(f.h.magic,hydronic::MAGIC,sizeof(f.h.magic));
        if (!tag(f.h,f.tag)) return false;
        auto *p=allocDataPacket();
        if (!p) return false;
        p->to=peer;
        p->channel=channel;
        p->want_ack=false;
        p->hop_limit=config.lora.hop_limit;
        p->decoded.payload.size=sizeof(f);
        memcpy(p->decoded.payload.bytes,&f,sizeof(f));
        service->sendToMesh(p);
        return true;
    }
    void command(uint8_t op,uint32_t now) {
        focus=true;
        lastActivity=now;
        failed=true;
        if (!storage || !paired() || counter==UINT32_MAX) return;
        if (nv.putUInt("sent",counter+1)!=4) return;
        view.begin(++counter,now,op);
        failed=!sendCode(op,counter);
    }
    ProcessMessage handleReceived(const meshtastic_MeshPacket &p) override {
        if (!hydronic::isHydronicFrame(p.decoded.payload.bytes,p.decoded.payload.size) || p.via_mqtt || p.pki_encrypted ||
            p.transport_mechanism!=meshtastic_MeshPacket_TransportMechanism_TRANSPORT_LORA ||
            !paired() || !cycle.authorized(p.from,peer,p.to,me(),p.channel==channel)) return ProcessMessage::CONTINUE;
        Frame f;
        memcpy(&f,p.decoded.payload.bytes,sizeof(f));
        auto &h=f.h;
        uint8_t expected[16];
        if (h.from!=p.from || h.to!=p.to || !tag(h,expected)) return ProcessMessage::CONTINUE;
        volatile uint8_t mismatch=0;
        for (int j=0;j<16;++j) mismatch |= expected[j]^f.tag[j];
        if (mismatch) return ProcessMessage::CONTINUE;
        uint32_t now=millis();
        if (remote) {
            if (!view.receive(h.id,h.code,h.seconds,now)) return ProcessMessage::STOP;
            failed=false;
        } else {
            if (h.seconds || !cycle.valid(h.code,h.id)) return ProcessMessage::STOP;
            source=h.from;
            // STOP is electrical first, even if the persistence write fails.
            if(h.code==Stop) outputOff();
            bool fresh=h.id!=cycle.last;
            if(fresh && (!storage || nv.putUInt("seen",h.id)!=4)) {
                outputOff();
                failed=true;
                sendCode(Fault,h.id);
                return ProcessMessage::STOP;
            }
            now=millis();
            bool wasOn=cycle.phase==Running;
            bool expired=wasOn && !cycle.left(now);
            if(expired) outputOff();
            cycle.apply(h.code,h.id,now);
            if(h.code==Start && fresh && !wasOn && cycle.phase==Running) {
                if(failed || !outputOn()) { outputOff(); failed=true; }
            } else if(expired && h.code==Start && fresh) {
                // A repeat received on the expiry tick cannot restart an expired cycle.
                outputOff();
            }
            sendCode(failed?Fault:cycle.phase,h.id,cycle.left(now));
        }
        lastActivity=now;
        setIntervalFromNow(0);
        rssi=p.rx_rssi; snr=p.rx_snr;
        hops=p.hop_start && p.hop_start>=p.hop_limit ? p.hop_start-p.hop_limit : -1;
        focus=true;
        return ProcessMessage::STOP;
    }
    int32_t runOnce() override {
        uint32_t now=millis();
        if (remote) {
            int action=prg.sample(digitalRead(BUTTON_PIN)==LOW,now);
#if HYDRONIC_ROLE == 1
            if (action) hydronicWakeAction=0;
            else if (hydronicWakeAction) {
                action=hydronicWakeAction;
                hydronicWakeAction=0;
            }
#endif
            if (action==Stop) command(Stop,now);
            else if (action==Start) command(Start,now);
        } else {
            int old=cycle.phase;
            cycle.tick(now);
            if(old==Running && cycle.phase==Stopped) outputOff();
            if (old!=cycle.phase) {
                lastActivity=now;
                sendCode(cycle.phase,cycle.last,cycle.left(now));
                focus=true;
            }
        }
        if (!ready) {
            ready=true;
            focus=true;
            if (remote && !view.id && !failed && paired()) command(Status,now);
        }
        if (HWCDC::isPlugged() || (powerStatus && powerStatus->getHasUSB())) lastUSB=now;
        const bool usb=now-lastUSB<3000;
        const bool idle=ready && now-lastActivity>=15000;
        const bool maySleep=!usb && !config.network.wifi_enabled && !config.power.is_power_saving;
        if (remote) {
            // Wait for STOPPED, or show a communication error for a bounded time.
            bool settled=view.phase==Stopped && !failed;
            bool timeout=(failed || view.phase==Fault || view.lost(now) || !view.id) &&
                         now-lastActivity>=90000;
            bool finished=settled && now-view.at>=3000U;
            if ((finished || (idle && timeout)) && maySleep && !config.device.button_gpio &&
                !prg.down && !prg.raw && digitalRead(BUTTON_PIN)==HIGH &&
                now-prg.at>250 && doPreflightSleep()) {
                doDeepSleep(portMAX_DELAY,false,false);
            }
            int page=(!storage || failed || !paired())?-2:view.display(now);
            bool changed=hydronicPage()!=page;
            hydronicPage()=page;
            if (finished && page==-5) {
                focus=false;
                if (screen && screen->isScreenOn()) screen->setOn(false);
                return 50;
            }
            if (changed) redraw=now-1000U;
            bool keep=(view.waiting || view.phase==Running || (settled && !finished)) && !view.lost(now) && !failed;
            if (ready && screen && !screen->isScreenOn() && !focus) {
                if(!keep) return 15;
                if(now-redraw>=500) focus=true;
            }
        } else {
            uint32_t remaining=cycle.left(now);
            hydronicPage()=remaining?int((remaining+59)/60):-5;
            if (!remaining) {
                if (screen && screen->isScreenOn()) screen->setOn(false);
                if (!idle || failed) return 100;
                dark=true;
#if HYDRONIC_ROLE == 2
                auto *radio=RadioLibInterface::instance;
                if (maySleep && radio && now-lastSleep>250 && digitalRead(LORA_DIO1)==LOW &&
                    digitalRead(BUTTON_PIN)==HIGH && doPreflightSleep() && radio->hydronicIdleRx()) {
                    slept=true;
                    const auto cause=doLightSleep(10000);
                    LOG_DEBUG("Hydronic RX wake cause=%d", int(cause));
                    lastSleep=millis();
                } else if (!maySleep && slept) {
                    setBluetoothEnable(true);
                    slept=false;
                }
#endif
                return 100;
            }
            if (ready && screen && !screen->isScreenOn() && now-redraw>=500) focus=true;
            if (dark) {
                dark=false;
                if (slept) setBluetoothEnable(true);
                slept=false;
                focus=true;
            }
        }
        if (ready && (focus || now-redraw>=1000)) {
            UIFrameEvent e{};
            if (focus) {
                requestFocus();
                if (screen) screen->setOn(true);
                e.action=UIFrameEvent::REGENERATE_FRAMESET;
            }
            notifyObservers(&e);
            redraw=now;
            focus=false;
        }
        return 15;
    }

  public:
    HydronicModule():SinglePortModule("Hydronic",meshtastic_PortNum_PRIVATE_APP),concurrency::OSThread("Hydronic") {
        storage=nv.begin(remote?"hydr-tx":"hydr-rx",false);
        if (storage) storage=hydronic::installPair(nv,me());
        if (storage) {
            counter=nv.getUInt("sent",0);
            cycle.last=nv.getUInt("seen",0);
        }
        if (remote) {
            static_assert(BUTTON_PIN==0, "Heltec V4.2 PRG expected on GPIO0");
            pinMode(BUTTON_PIN,INPUT_PULLUP);
            prg.at=millis();
        } else {
            pinMode(47,OUTPUT);
            cutPower(nullptr);
            esp_timer_create_args_t timerArgs{};
            timerArgs.callback=cutPower;
            timerArgs.name="hydro-limit";
            if(esp_timer_create(&timerArgs,&cutoff)!=ESP_OK) failed=true;
            pinMode(LED_POWER,OUTPUT);
            digitalWrite(LED_POWER,LOW);
        }
    }
    bool wantUIFrame() override { return true; }
    Observable<const UIFrameEvent *> *getUIFrameObservable() override { return this; }
    void drawFrame(OLEDDisplay *d, OLEDDisplayUiState *, int16_t x, int16_t y) override {
        hydronicEcoDraw(d,x,y,hydronicPage());
    }
};
