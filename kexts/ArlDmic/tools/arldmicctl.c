// arldmicctl.c - 用户态 root 命令行调试工具，对接 ArlDmicUserClient
#include "ArlDmicShared.h"

#include <IOKit/IOKitLib.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

static io_connect_t open_client(void) {
    io_service_t svc = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching(ARL_DMIC_SERVICE_NAME));
    if (!svc) {
        fprintf(stderr, "ERROR: IOService '%s' not found (is ArlDmic.kext loaded?)\n", ARL_DMIC_SERVICE_NAME);
        return IO_OBJECT_NULL;
    }
    io_connect_t conn = IO_OBJECT_NULL;
    kern_return_t kr = IOServiceOpen(svc, mach_task_self(), 0, &conn);
    IOObjectRelease(svc);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "ERROR: IOServiceOpen failed: 0x%x (run as root)\n", kr);
        return IO_OBJECT_NULL;
    }
    return conn;
}

static int do_dump(io_connect_t conn) {
    ArlStateDump d;
    size_t outSz = sizeof(d);
    kern_return_t kr = IOConnectCallStructMethod(conn, kArlDmicCmdDumpState, NULL, 0, &d, &outSz);
    if (kr != KERN_SUCCESS) { fprintf(stderr, "dump failed: 0x%x\n", kr); return 1; }
    printf("PCI real=%04x:%04x subsys=%04x:%04x class=%06x rev=%02x cmd=0x%04x PM=D%u bar_ok=%u\n",
           d.real_vdid & 0xFFFF, d.real_vdid >> 16, d.subsys & 0xFFFF, d.subsys >> 16,
           d.class_rev >> 8, d.class_rev & 0xFF, d.pci_cmd, d.pm_state, d.bar_readable);
    printf("PGCTL(0x44)=%08x CGCTL(0x48)=%08x\n", d.pgctl, d.cgctl);
    if (!d.bar_readable) {
        printf("BARs not readable (device in D%u or mem decode off).\n", d.pm_state);
        return 0;
    }
    printf("BAR0=0x%llx(len=0x%llx) BAR4=0x%llx(len=0x%llx)\n",
           d.bar0_phys, d.bar0_len, d.bar4_phys, d.bar4_len);
    printf("HDA GCAP=%04x(iss=%u oss=%u bss=%u) GCTL=%08x WAKESTS=%04x INTCTL=%08x INTSTS=%08x LLCH=%08x\n",
           d.gcap, d.iss, d.oss, d.bss, d.gctl, d.wakests, d.intctl, d.intsts, d.llch);
    printf("CAPS PP@0x%x(PPCTL=%08x PPSTS=%08x) SPIB@0x%x(SPBFCCTL=%08x) ML@0x%x\n",
           d.pp_off, d.ppctl, d.ppsts, d.spib_off, d.spbfcctl, d.ml_off);
    for (uint32_t i = 0; i < d.stream_count; i++) {
        const char *k = (i < d.iss) ? "in" : ((i < d.iss + d.oss) ? "out" : "bi");
        const ArlStreamInfo *s = &d.streams[i];
        printf("  SD%02u(%-3s) CTL=%08x tag=%2u run=%u LPIB=%08x CBL=%08x LVI=%04x FMT=%04x BDL=%08x:%08x SPIB=%08x\n",
               i, k, s->ctl_sts, (s->ctl_sts >> 20) & 0xF, (s->ctl_sts >> 1) & 1,
               s->lpib, s->cbl, s->lvi, s->fmt, s->bdlu, s->bdll, s->spib);
    }
    printf("ACE HFDSSCS=%08x(SPA=%u CPA=%u) HFINTIPPTR=%08x HfHIPCIE=%08x HFPWRCTL=%08x HFPWRSTS=%08x D0I3C=%04x\n",
           d.hfdsscs, (d.hfdsscs >> 16) & 1, (d.hfdsscs >> 24) & 1,
           d.hfintipptr, d.hfhipcie, d.hfpwrctl, d.hfpwrsts, d.d0i3c);
    if (d.high_regs_valid) {
        printf("ACE HIGH CXCAP=%08x CXCTL=%08x(SPA=%u CPA=%u) HFFLGPXQWY=%08x ERR=%08x\n",
               d.cxcap, d.cxctl, d.cxctl & 1, (d.cxctl >> 8) & 1, d.hfflgpxqwy, d.hfflgpxqwy_err);
        printf("ACE IPC  IDR=%08x IDA=%08x TDR=%08x TDA=%08x\n",
               d.hipcidr, d.hipcida, d.hipctdr, d.hipctda);
    } else {
        printf("ACE HIGH regs skipped (DSP powered down).\n");
    }
    return 0;
}

static int do_nhlt(io_connect_t conn, const char *outPath) {
    uint8_t *buf = (uint8_t *)malloc(65536);
    size_t outSz = 65536;
    kern_return_t kr = IOConnectCallStructMethod(conn, kArlDmicCmdReadNhlt, NULL, 0, buf, &outSz);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "read-nhlt failed: 0x%x (size=%zu)\n", kr, outSz);
        free(buf);
        return 1;
    }
    FILE *f = fopen(outPath, "wb");
    if (!f) { perror("fopen"); free(buf); return 1; }
    fwrite(buf, 1, outSz, f);
    fclose(f);
    printf("Saved NHLT (%zu bytes) to %s (sig=%.4s ep_count=%u)\n", outSz, outPath, (char *)buf, outSz > 36 ? buf[36] : 0);
    free(buf);
    return 0;
}

static int do_boot(io_connect_t conn, const char *fwPath, uint32_t sidx, uint32_t stag, uint32_t payOff) {
    ArlBootReq req;
    memset(&req, 0, sizeof(req));
    strncpy(req.fw_path, fwPath, sizeof(req.fw_path) - 1);
    req.payload_offset = payOff;
    req.cl_stream_idx = sidx;
    req.cl_stream_tag = stag;
    req.timeout_ms = 2500;

    ArlBootResp resp;
    size_t outSz = sizeof(resp);
    kern_return_t kr = IOConnectCallStructMethod(conn, kArlDmicCmdBootDsp, &req, sizeof(req), &resp, &outSz);
    if (kr != KERN_SUCCESS) { fprintf(stderr, "boot ioctl failed: 0x%x\n", kr); return 1; }
    printf("BOOT status=%d failed_step=%u elapsed=%ums fw=%u payOff=0x%x stripped=%u cl_lpib=%u\n",
           resp.status, resp.failed_step, resp.elapsed_ms, resp.fw_size, resp.payload_offset, resp.stripped_size, resp.cl_lpib);
    printf("  HFDSSCS=%08x HFPWRSTS=%08x CXCTL=%08x ROM_STS=%08x ROM_ERR=%08x SRAM_STS=%08x SRAM_ERR=%08x\n",
           resp.hfdsscs, resp.hfpwrsts, resp.cxctl, resp.rom_sts, resp.rom_err, resp.sram_rom_sts, resp.sram_rom_err);
    printf("  FW_READY primary=%08x ext=%08x\n", resp.fw_ready_primary, resp.fw_ready_ext);
    return resp.status == 0 ? 0 : 2;
}

static int do_ipc4(io_connect_t conn, uint32_t primary, uint32_t ext, const char *payloadPath) {
    ArlIpc4Req req;
    memset(&req, 0, sizeof(req));
    req.primary = primary;
    req.extension = ext;
    req.timeout_ms = 1000;
    if (payloadPath && strcmp(payloadPath, "-") != 0) {
        FILE *f = fopen(payloadPath, "rb");
        if (!f) { perror("fopen payload"); return 1; }
        req.tx_size = (uint32_t)fread(req.tx_data, 1, ARL_DMIC_MAX_IPC_DATA, f);
        fclose(f);
    }
    ArlIpc4Resp resp;
    size_t outSz = sizeof(resp);
    kern_return_t kr = IOConnectCallStructMethod(conn, kArlDmicCmdSendIpc4, &req, sizeof(req), &resp, &outSz);
    if (kr != KERN_SUCCESS) { fprintf(stderr, "ipc4 ioctl failed: 0x%x\n", kr); return 1; }
    printf("IPC4 status=%d reply=%08x:%08x err_code=%u hipcida=%08x hipctdr=%08x rom=%08x/%08x rx=%u\n",
           resp.status, resp.reply_primary, resp.reply_extension,
           resp.reply_primary & 0xFFFFFFu, resp.hipcida, resp.hipctdr,
           resp.rom_sts, resp.rom_err, resp.rx_size);
    if (resp.rx_size > 0) {
        uint32_t show = resp.rx_size > 64 ? 64 : resp.rx_size;
        printf("  rx[0..%u]: ", show);
        for (uint32_t i = 0; i < show; i++) printf("%02x", resp.rx_data[i]);
        printf("\n");
    }
    return resp.status == 0 ? 0 : 2;
}

static int do_poll(io_connect_t conn) {
    ArlIpc4Resp resp;
    size_t outSz = sizeof(resp);
    kern_return_t kr = IOConnectCallStructMethod(conn, kArlDmicCmdPollNotify, NULL, 0, &resp, &outSz);
    if (kr != KERN_SUCCESS) { fprintf(stderr, "poll ioctl failed: 0x%x\n", kr); return 1; }
    printf("POLL status=%d primary=%08x ext=%08x hipcida=%08x hipctdr=%08x rom=%08x/%08x\n",
           resp.status, resp.reply_primary, resp.reply_extension,
           resp.hipcida, resp.hipctdr, resp.rom_sts, resp.rom_err);
    return 0;
}

static int do_cap_start(io_connect_t conn, uint32_t sidx, uint32_t stag, uint32_t fmt, uint32_t ringBytes, uint32_t startDma) {
    ArlCaptureStartReq req = { sidx, stag, fmt, ringBytes, 4096, startDma };
    ArlCaptureStat st;
    size_t outSz = sizeof(st);
    kern_return_t kr = IOConnectCallStructMethod(conn, kArlDmicCmdCaptureStart, &req, sizeof(req), &st, &outSz);
    if (kr != KERN_SUCCESS) { fprintf(stderr, "cap-start failed: 0x%x\n", kr); return 1; }
    printf("CAP_START active=%u SD%u tag=%u ring=%u lpib=%u ctl=%08x bdl=0x%llx rom=%08x/%08x\n",
           st.active, st.stream_idx, st.stream_tag, st.ring_bytes, st.lpib, st.sd_ctl_sts,
           st.bdl_iova, st.hfflgpxqwy, st.hfflgpxqwy_err);
    return 0;
}

static int do_cap_grab(io_connect_t conn, uint32_t ms, const char *outPath) {
    mach_vm_address_t addr = 0;
    mach_vm_size_t size = 0;
    kern_return_t kr = IOConnectMapMemory64(conn, 0, mach_task_self(), &addr, &size, kIOMapAnywhere);
    if (kr != KERN_SUCCESS) { fprintf(stderr, "IOConnectMapMemory64 failed: 0x%x\n", kr); return 1; }

    ArlCaptureStat st0, st1;
    size_t s0 = sizeof(st0), s1 = sizeof(st1);
    IOConnectCallStructMethod(conn, kArlDmicCmdCaptureStat, NULL, 0, &st0, &s0);
    usleep(ms * 1000);
    IOConnectCallStructMethod(conn, kArlDmicCmdCaptureStat, NULL, 0, &st1, &s1);
    printf("CAP_GRAB ring=%llu lpib: %u -> %u ctl=%08x rom=%08x/%08x\n",
           (unsigned long long)size, st0.lpib, st1.lpib, st1.sd_ctl_sts, st1.hfflgpxqwy, st1.hfflgpxqwy_err);

    FILE *f = fopen(outPath, "wb");
    if (!f) { perror("fopen"); IOConnectUnmapMemory64(conn, 0, mach_task_self(), addr); return 1; }
    fwrite((const void *)(uintptr_t)addr, 1, (size_t)size, f);
    fclose(f);
    IOConnectUnmapMemory64(conn, 0, mach_task_self(), addr);
    printf("Dumped %llu bytes to %s\n", (unsigned long long)size, outPath);
    return 0;
}

static int do_powerdown(io_connect_t conn) {
    kern_return_t kr = IOConnectCallScalarMethod(conn, kArlDmicCmdPowerDown, NULL, 0, NULL, NULL);
    printf("POWERDOWN kr=0x%x\n", kr);
    return kr == KERN_SUCCESS ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage:\n"
                "  arldmicctl dump\n"
                "  arldmicctl nhlt <out.bin>\n"
                "  arldmicctl boot <fw.ri> <cl_sidx> <cl_stag> [payload_off]\n"
                "  arldmicctl ipc4 <hex_primary> <hex_ext> [payload.bin|-]\n"
                "  arldmicctl poll\n"
                "  arldmicctl cap-start <sidx> <stag> <hex_fmt> <ring_bytes> <start_dma:0|1>\n"
                "  arldmicctl cap-grab <ms> <out.raw>\n"
                "  arldmicctl cap-stop\n"
                "  arldmicctl powerdown\n");
        return 1;
    }
    io_connect_t conn = open_client();
    if (!conn) return 1;
    int rc = 0;
    if (strcmp(argv[1], "dump") == 0) {
        rc = do_dump(conn);
    } else if (strcmp(argv[1], "nhlt") == 0 && argc >= 3) {
        rc = do_nhlt(conn, argv[2]);
    } else if (strcmp(argv[1], "boot") == 0 && argc >= 5) {
        uint32_t payOff = argc >= 6 ? (uint32_t)strtoul(argv[5], NULL, 0) : 0;
        rc = do_boot(conn, argv[2], (uint32_t)strtoul(argv[3], NULL, 0), (uint32_t)strtoul(argv[4], NULL, 0), payOff);
    } else if (strcmp(argv[1], "ipc4") == 0 && argc >= 4) {
        rc = do_ipc4(conn, (uint32_t)strtoul(argv[2], NULL, 16), (uint32_t)strtoul(argv[3], NULL, 16), argc >= 5 ? argv[4] : NULL);
    } else if (strcmp(argv[1], "poll") == 0) {
        rc = do_poll(conn);
    } else if (strcmp(argv[1], "cap-start") == 0 && argc >= 7) {
        rc = do_cap_start(conn, (uint32_t)strtoul(argv[2], NULL, 0), (uint32_t)strtoul(argv[3], NULL, 0),
                          (uint32_t)strtoul(argv[4], NULL, 16), (uint32_t)strtoul(argv[5], NULL, 0),
                          (uint32_t)strtoul(argv[6], NULL, 0));
    } else if (strcmp(argv[1], "cap-grab") == 0 && argc >= 4) {
        rc = do_cap_grab(conn, (uint32_t)strtoul(argv[2], NULL, 0), argv[3]);
    } else if (strcmp(argv[1], "cap-stop") == 0) {
        kern_return_t kr = IOConnectCallScalarMethod(conn, kArlDmicCmdCaptureStop, NULL, 0, NULL, NULL);
        printf("CAP_STOP kr=0x%x\n", kr);
        rc = kr == KERN_SUCCESS ? 0 : 1;
    } else if (strcmp(argv[1], "powerdown") == 0) {
        rc = do_powerdown(conn);
    } else {
        fprintf(stderr, "Invalid args\n");
        rc = 1;
    }
    IOServiceClose(conn);
    return rc;
}
