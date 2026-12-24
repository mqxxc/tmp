 

#include "xparameters.h"
#include "xil_cache.h"
#include "xil_printf.h"

#include "lwip/init.h"
#include "lwip/netif.h"
#include "lwip/ip4_addr.h"
#include "lwip/pbuf.h"
#include "lwip/err.h"
#include "xil_io.h"
#include "xil_types.h"
#include "sleep.h"
#include "platform.h"
#include "ws2812b.h"
#include "fac_coeff_q8_16.h"



/* ============ 寄存器表 (基地址 0x43C0_0000, 地址单位为字节) ============ */
#define RB1_BASE        0x43C00000u

#define USB_WCNT        0x43D00000u
#define USB_RCNT        0x43D00004u
#define USB_READ        0x43D00008u
#define USB_WRITE       0x43D0000Cu
/* 公共寄存器: 偏移 0~7, 落在两个 32bit 字内 */
#define REG_W0          0x000u   /* [8]=cmd_power_on [16]=cmd_power_off */
#define REG_W1          0x004u   /* [0]=led_ctrl_en [16+:8]=spi_length [24+:8]=spi_addr */
#define REG_W2          0x008u
/* sensor A / B 寄存器偏移: A 从 0x100 起, B 从 0x200 起 */
#define SENSOR_A_OFS    0x100u
#define SENSOR_B_OFS    0x200u
#define R_CAM_CTRL      0x00u    /* [7:0]  reg_camera_control */
#define R_WIN_Y         0x04u    /* {window_y_start[31:16], window_y_len[15:0]} */
#define R_WIN_X         0x08u    /* {window_x_start[31:16], window_x_len[15:0]} */
#define R_TEXP1         0x0Cu    /* [31:0] 曝光时间, 单位 50ns */
#define R_TEXP2         0x10u    /* [31:0] HDR 第二路曝光, 单位 50ns */
#define R_F2F           0x14u    /* [31:0] 帧间隔, 单位 50ns */
#define R_MERGE         0x18u    /* [7 :0]
/* reg_camera_control 位定义 */
#define CAM_CTRL_SENSOR_RST  0x04u /* bit2 复位传感器 */
#define CAM_CTRL_LVDS_TRAIN  0x08u /* bit3 启动 LVDS 训练 (上升沿触发) */
#define CAM_CTRL_FRAME_REQ   0x10u /* bit4 帧请求/开始采集 (上升沿触发) */
#define CAM_CTRL_TEMP_READ   0x40u /* bit6 温度读取 (MAX6627) */
#define CAM_CTRL_CONT_FRAME  0x90u /* bit7 连续帧使能 */
#define CAM_CTRL_STOP	     0x00u

/* SPI 寄存器窗口: A=0x1000, B=0x1400, 4 字节步进, 只有低字节有效 */
#define SPI_A_OFS       0x1000u
#define SPI_B_OFS       0x1400u
#define SPI_GAP_US      3       /* 每次 SPI 操作间隔必须大于 5us */

/* PL 状态回读 (不属于新寄存器表) */
#define PSRW_RO7        0x43C0001Cu  /* DDR 写地址 */
#define PSRW_RO8        0x43C00020u  /* 帧计数 */

/* 传感器选择 */
#define SENSOR_A             1
#define SENSOR_B             2
#define SENSOR_AB            3


/* ============ 手动声明 lwIP 适配层函� ============ */
extern struct netif *xemac_add(struct netif *netif, ip_addr_t *ipaddr,
                               ip_addr_t *netmask, ip_addr_t *gw,
                               unsigned char *mac, unsigned mac_baseaddr);
extern void xemacif_input(struct netif *netif);

/* ============ 用户可配置参� ============ */

#define DDR_BASE_ADDR  0x30000000
#define UPLOAD_TOTAL_LEN  (64 * 1024)
#define FRAME_PAYLOAD_SIZE  1024
#define IMG_BYTE_NUM  (148*32*4096*2) 

//static const unsigned char gmax2518_cfg[256] = {
unsigned char gmax2518_cfg[256] = {
    /* 0x00 */ 0xA0, 0x04, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00,
    /* 0x08 */ 0x00, 0x00, 0x00, 0x00, 0x37, 0x10, 0x00, 0x00,
    /* 0x10 */ 0x00, 0xC0, 0x00, 0x06, 0x00, 0x00, 0x10, 0x00,
    /* 0x18 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* 0x20 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* 0x28 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* 0x30 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* 0x38 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* 0x40 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* 0x48 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* 0x50 */ 0x00, 0x00, 0x00, 0x34, 0x10, 0x00, 0x00, 0x06,
    /* 0x58 */ 0x0F, 0x02, 0x04, 0x00, 0x01, 0x21, 0x23, 0x01,
    /* 0x60 */ 0x68, 0x92, 0x04, 0x16, 0x01, 0x30, 0xF0, 0xFF,
    /* 0x68 */ 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    /* 0x70 */ 0xFF, 0xFF, 0xFF, 0x02, 0x0C, 0x50, 0x40, 0x0B,
    /* 0x78 */ 0x05, 0x20, 0x51, 0x01, 0x12, 0x03, 0x74, 0x50,
    /* 0x80 */ 0xC2, 0x27, 0x00, 0x04, 0x30, 0x02, 0x09, 0x1F,
    /* 0x88 */ 0x80, 0xF0, 0x09, 0x28, 0x03, 0x7C, 0x50, 0xC2,
    /* 0x90 */ 0x27, 0x21, 0x8C, 0x20, 0xC2, 0xFF, 0x4B, 0xA4,
    /* 0x98 */ 0xA1, 0x40, 0x0E, 0x41, 0xFC, 0x1F, 0x81, 0x0C,
    /* 0xA0 */ 0xA8, 0x00, 0x1B, 0x1B, 0x02, 0x0C, 0x00, 0x00,
    /* 0xA8 */ 0x8D, 0x02, 0x20, 0x30, 0x40, 0x09, 0x01, 0x7C,
    /* 0xB0 */ 0x30, 0xC2, 0xFF, 0x01, 0x00, 0x03, 0x03, 0x1D,
    /* 0xB8 */ 0x7C, 0xA2, 0x44, 0x26, 0x00, 0x00, 0x00, 0x00,
    /* 0xC0 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* 0xC8 */ 0x00, 0x00, 0x80, 0x00, 0x1B, 0x21, 0xC0, 0x60,
    /* 0xD0 */ 0x60, 0x3C, 0x0B, 0x38, 0x7C, 0x0E, 0xDF, 0x0D,
    /* 0xD8 */ 0xE3, 0x8F, 0x2A, 0x00, 0x00, 0x00, 0x00, 0x00,
    /* 0xE0 */ 0x65, 0x00, 0x8A, 0xA2, 0x28, 0x28, 0x0A, 0x8A,
    /* 0xE8 */ 0xBE, 0x1F, 0x14, 0x01, 0x0D, 0x00, 0x09, 0x28,
    /* 0xF0 */ 0x28, 0x28, 0x28, 0xE8, 0x00, 0x00, 0x00, 0x00,
    /* 0xF8 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

/* ============ 寄存器读写 (字节偏移, 32bit 访问) ============ */
static inline void rb1_wr(u32 ofs, u32 val)
{
	Xil_Out32(RB1_BASE + ofs, val);
}

static inline u32 rb1_rd(u32 ofs)
{
	return Xil_In32(RB1_BASE + ofs);
}

static u32 sensor_ofs(u8 sel)
{
	return (sel == SENSOR_B) ? SENSOR_B_OFS : SENSOR_A_OFS;
}

/* 触发一次 reg_camera_control 动作(上升沿) */
void cam_ctrl_trig(u8 sel, u32 bits)
{
	rb1_wr(sensor_ofs(sel) + R_CAM_CTRL, 0x00);
	rb1_wr(sensor_ofs(sel) + R_CAM_CTRL, bits);
}

/* 对 sel 选中的传感器(A/B)逐个触发 */
void cam_ctrl_trig_all(u8 sel, u32 bits)
{


	if (sel & SENSOR_A) cam_ctrl_trig(SENSOR_A, CAM_CTRL_STOP);
	if (sel & SENSOR_B) cam_ctrl_trig(SENSOR_B, CAM_CTRL_STOP);
	usleep(1000);

	if (sel & SENSOR_A) cam_ctrl_trig(SENSOR_A, bits);
	if (sel & SENSOR_B) cam_ctrl_trig(SENSOR_B, bits);
}

void eth_led1(u8 on)
{
	rb1_wr(REG_W1, on ? 0x1u : 0x0u);
}

void gmax2518_pwr_on(void)
{


	rb1_wr(REG_W0, 0x1u << 16);   /* cmd_power_off */
	sleep(1);
	rb1_wr(REG_W0, 0x1u << 8);   /* cmd_power_on */

    xil_printf("GMAX2518 power on\r\n");
    sleep(1);
}

/* SPI 窗口读写: 第 n 项对应传感器手册寄存器 n, 只有低字节有效 */
static void spi_wr(u8 sel, u8 reg, u8 data)
{
	rb1_wr(((sel == SENSOR_B) ? SPI_B_OFS : SPI_A_OFS) + ((u32)reg << 2),
	       (u32)data);
	usleep(SPI_GAP_US);
}

static u8 spi_rd(u8 sel, u8 reg)
{
	u8 v = (u8)(rb1_rd(((sel == SENSOR_B) ? SPI_B_OFS : SPI_A_OFS)
	                   + ((u32)reg << 2)) & 0xFFu);
	usleep(SPI_GAP_US);
	return v;
}



static u8 BOARD_MAC[6] = {0x00, 0x0a, 0x35, 0x00, 0x01, 0x02};
static u8 DST_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

#define ETHERTYPE_CUSTOM  0x8888

/* ============ 全局变量 ============ */

static struct netif g_netif;

/* ============ 自定义帧� ============ */

struct frame_hdr {
    u32 magic;       // 0x55AA55AA
    u32 seq;
    u32 total_len;
    u32 offset;
    u32 data_len;
};



/* ============ 直接发�原� MAC � ============
 * 关键：用 netif->linkoutput（底� low_level_output�
 * 绕开 netif->output（默� etharp_output，只处理 IP 包）
 */
static int send_raw_mac_frame(struct netif *netif,
                              const u8 *dst_mac,
                              const u8 *src_mac,
                              u16 ethertype,
                              const u8 *payload, u16 payload_len)
{
    // 完整以太网帧 = dst_mac(6) + src_mac(6) + EtherType(2) + payload
    u16 frame_len = 14 + payload_len;
    if (frame_len < 60) frame_len = 60;  // 以太网最小帧�

    // PBUF_LINK：协议栈不会再加任何头，payload 里就是完整以太网�
    struct pbuf *p = pbuf_alloc(PBUF_LINK, frame_len, PBUF_RAM);
    if (p == NULL) {
        xil_printf("  ERROR: pbuf_alloc failed\r\n");
        return -1;
    }

    u8 *buf = (u8 *)p->payload;

    // 填以太网�
    memcpy(buf + 0,  dst_mac,    6);
    memcpy(buf + 6,  src_mac,    6);
    buf[12] = (ethertype >> 8) & 0xFF;
    buf[13] = ethertype & 0xFF;

    // 濉� payload
    if (payload_len > 0 && payload != NULL) {
        memcpy(buf + 14, payload, payload_len);
    }

    // 剩余� 0 到最小帧�
    if (frame_len > 14 + payload_len) {
        memset(buf + 14 + payload_len, 0,
               frame_len - (14 + payload_len));
    }

    // � linkoutput 直接发，绕开 ARP/IP/UDP
    err_t err;
    if (netif->linkoutput != NULL) {
        err = netif->linkoutput(netif, p);
    } else {
        // 有些 lwIP 版本 linkoutput � output，用 NULL arg �
        err = netif->output(netif, p, NULL);
    }

    pbuf_free(p);

    if (err != ERR_OK) {
        xil_printf("  ERROR: output failed, err=%d\r\n", err);
        return -1;
    }

    return 0;
}

/* ============ DDR 数据上传 ============ */

int upload_ddr_raw_mac(u32 ddr_addr, u32 total_len)
{
    u8 *src = (u8 *)ddr_addr;
    u32 offset = 0;
    u32 seq = 0;

    xil_printf("Start RAW MAC upload: addr=0x%08X, len=%d bytes\r\n",
               ddr_addr, total_len);

    while (offset < total_len) {
        u32 chunk = total_len - offset;
        if (chunk > FRAME_PAYLOAD_SIZE) {
            chunk = FRAME_PAYLOAD_SIZE;
        }

        struct frame_hdr hdr;
        hdr.magic     = 0x55AA55AA;
        hdr.seq       = seq++;
        hdr.total_len = total_len;
        hdr.offset    = offset;
        hdr.data_len  = chunk;

        u8 payload[FRAME_PAYLOAD_SIZE + sizeof(struct frame_hdr)];
        memcpy(payload, &hdr, sizeof(hdr));
        memcpy(payload + sizeof(hdr), src + offset, chunk);

        if (send_raw_mac_frame(&g_netif, DST_MAC, BOARD_MAC,
                               ETHERTYPE_CUSTOM, payload,
                               sizeof(hdr) + chunk) != 0) {
            return -1;
        }

        offset += chunk;

        if ((seq % 10) == 0) {
            xil_printf("  sent %d frames, offset=%d/%d\r\n",
                       seq, offset, total_len);
        }
    }

    xil_printf("RAW MAC upload complete! total frames=%d\r\n", seq);
    return 0;
}


// 1) 函数签名加三个参数
int send_fixed_1024(u32 ddr_addr, u32 seq, u32 offset, u32 total_len)
{
    u8 *src = (u8 *)ddr_addr;
    const u16 data_len = 1024;
    const u16 hdr_size = sizeof(struct frame_hdr);
    const u16 payload_total = hdr_size + data_len;   // 1044
    const u16 frame_len = 14 + payload_total;          // 1058 (无需填充�> 60)

    // 直接� pbuf 里构造完整以太网帧，省去中间 buffer
    struct pbuf *p = pbuf_alloc(PBUF_LINK, frame_len, PBUF_RAM);
    if (p == NULL) {
        xil_printf("  send_fixed_1024: pbuf_alloc FAILED\r\n");
        return -1;
    }

    u8 *buf = (u8 *)p->payload;

    memcpy(buf + 0,  DST_MAC,   6);
    memcpy(buf + 6,  BOARD_MAC, 6);
    buf[12] = (ETHERTYPE_CUSTOM >> 8) & 0xFF;
    buf[13] =  ETHERTYPE_CUSTOM       & 0xFF;


    struct frame_hdr fh;
    fh.magic     = 0x55AA55AA;
    fh.seq       = seq;          // 原来 0
    fh.total_len = total_len;    // 原来 data_len
    fh.offset    = offset;       // 原来 0
    fh.data_len  = data_len;
    memcpy(buf + 14, &fh, hdr_size);


    memcpy(buf + 14 + hdr_size, src, data_len);


    Xil_DCacheFlushRange((UINTPTR)src,     data_len);
    Xil_DCacheFlushRange((UINTPTR)buf,     frame_len);

    // 发�
    err_t err;
    if (g_netif.linkoutput != NULL) {
        err = g_netif.linkoutput(&g_netif, p);
    } else {
        err = g_netif.output(&g_netif, p, NULL);
    }

    pbuf_free(p);

    if (err != ERR_OK) {
        xil_printf("  send_fixed_1024 FAILED: addr=0x%08X, lwip_err=%d\r\n", ddr_addr, err);
        return -1;
    }

//    xil_printf("  send_fixed_1024 OK: addr=0x%08X, %d bytes\r\n", ddr_addr, data_len);
    return 0;
}


void ddr_init_pattern(u32 addr, u32 len)
{
    u32 *p  = (u32 *)addr;
    u32  nw = len / 4;          // 完整 u32 个数
    u32  rem = len % 4;         // 剩余不足 4 字节

    xil_printf("ddr_init_pattern: addr=0x%08X, len=%d (%d u32 + %d tail)\r\n",
               addr, len, nw, rem);

    for (u32 i = 0; i < nw; i++) {
        p[i] = 0;//i;                // 0, 1, 2, 3, ...
    }

    if (rem) {
        u8 *tail = (u8 *)(addr + nw * 4);
        for (u32 j = 0; j < rem; j++) {
            tail[j] = 0;
        }
    }

    Xil_DCacheFlushRange((UINTPTR)addr, len);

    // 打印前几个做 sanity check
    xil_printf("  first 8 u32:");
    for (int k = 0; k < 8 && k < (int)nw; k++) {
        xil_printf(" %08X", p[k]);
    }
    xil_printf("\r\n");
}

void lwip_init_system(void)
{
    ip_addr_t ipaddr, netmask, gw;
    unsigned char mac[6] = {0x00, 0x0a, 0x35, 0x00, 0x01, 0x02};

    xil_printf("Initializing lwIP...\r\n");

    lwip_init();

    IP4_ADDR(&ipaddr,  192, 168, 1, 10);
    IP4_ADDR(&netmask, 255, 255, 255, 0);
    IP4_ADDR(&gw,      192, 168, 1, 1);

    xemac_add(&g_netif, &ipaddr, &netmask, &gw, mac, XPAR_XEMACPS_0_BASEADDR);

    netif_set_default(&g_netif);
    netif_set_up(&g_netif);

    // 打印 linkoutput 指针是否存在
    xil_printf("  netif->linkoutput = %p\r\n", g_netif.linkoutput);

    xil_printf("lwIP initialized.\r\n");
}


 

/* 单寄存器写 + 回读校验 */
int sensor_spi_write(u8 sel, u8 addr, u8 data)
{
    spi_wr(sel, addr, data);

    if (spi_rd(sel, addr) != data) {
        xil_printf("sensor_spi_write error; addr:%d , data:%d \r\n", addr, data);
        return 1;
    }
    return 0;
}

/* 整表写入: gmax2518_cfg[256] 逐项写入 SPI 窗口 (替代原 RB2 镜像载入) */
int sensor_cfg_table(u8 sel)
{
    int err = 0;
    for (int i = 0; i < 256; i++) {
        err |= sensor_spi_write(sel, (u8)i, gmax2518_cfg[i]);
    }
    return err;
}

void sensor_cfg_table_all(u8 sel)
{
    if (sel & SENSOR_A) sensor_cfg_table(SENSOR_A);
    if (sel & SENSOR_B) sensor_cfg_table(SENSOR_B);
}

/* LVDS 训练: 只触发, 训练结果不再从 FIFO 取 */
void sensor_training_start(u8 sel)
{
    cam_ctrl_trig(sel, CAM_CTRL_LVDS_TRAIN);
    usleep(1000);
    xil_printf("sensor %c training done!  \r\n", (sel == SENSOR_B) ? 'b' : 'a');
}

/* 图像窗口: 起始与长度在同一个 32bit 字 */
void sensor_set_window_y(u8 sel, u16 y_start, u16 y_len)
{
    rb1_wr(sensor_ofs(sel) + R_WIN_Y, ((u32)y_start << 16) | y_len);

    sensor_spi_write(sel,19,y_start&0xff);
    sensor_spi_write(sel,20,y_start>>8);

    sensor_spi_write(sel,21,y_len&0xff);
    sensor_spi_write(sel,22,y_len>>8);

}

/* 曝光时间: 入参单位 us, 寄存器单位 50ns (1us = 20) */
void sensor_set_texp(u8 sel, u32 us)
{
    rb1_wr(sensor_ofs(sel) + R_TEXP1, us * 20u);
}
/* 帧率: 入参单位 Hz, 寄存器单位 50ns (帧间隔 = 20,000,000 / Hz) */
void sensor_set_fps(u8 sel, u32 hz)
{
    if (hz == 0) return;
    rb1_wr(sensor_ofs(sel) + R_F2F, 20000000u / hz);
}


void set_x_win(u8 sel, u16 start, u16 len)
{
    rb1_wr(sensor_ofs(sel) + R_WIN_X,
           ((u32)start << 16) | (len & 0xFFFFu));
}




void set_img_merge(u8 sel, u8 merge_num)
{
    rb1_wr(sensor_ofs(sel) + R_MERGE,  merge_num & 0xFFu);
}

void write_usb_test(u32 len)
{
	for(u32 i=0;i<len;i++){
		Xil_Out32(USB_WRITE,i);
	}

}


u32 usb_read_count(void)
{

	return  Xil_In32(USB_RCNT);

}

void read_usb_test(void)
{
	u32 usb_read_dat[256];
	u32 rcnt = Xil_In32(USB_RCNT);
	u32 rcnt2;
	if(rcnt>0) {
		Xil_Out32(USB_READ,0x00000001);

		for(u32 i=0;i<rcnt;i++){
			usb_read_dat[i] = Xil_In32(USB_READ);
			rcnt2 = Xil_In32(USB_RCNT);
		}
	}
}



int send_frame_data(u32 start_addr)
{
//	u8 cache_num = 4;
    u32 len = 148*32*4096*2; 
    u32 frame_num = len/1024;
    u32 send_addr = start_addr;

    Xil_DCacheFlush();
    Xil_DCacheInvalidate();

    for(int i=0;i<frame_num;i++){
	   send_fixed_1024(send_addr, i, i * 1024, len);
	   send_addr += 1024;
	   usleep(50);
    }
//    cache_cnt++;
//	if(cache_cnt==4) cache_cnt=0;

    xil_printf("send_frame_data address : %8x \r\n",start_addr);
    return 0;
}

u32 check_addr(u32 addr){

	while(addr>=0x20000000){
		addr = addr - 0x10000000;
	}
	return addr;
}

u32 check_addr2(u32 addr){

	while(addr>=0x30000000){
		addr = addr - 0x10000000;
	}
	return addr;
}

int send_frame_data2(u32 cnt_trig)
{

    u32 len = 148*32*4096;
    u32 frame_num = len/1024;
    u32 start_addr = cnt_trig*len/2+0x10000000;
    start_addr = check_addr(start_addr);

    u32 send_addr = start_addr;
    u32 send_addr2 = start_addr+0x10000000;
    Xil_DCacheFlush();
    Xil_DCacheInvalidate();

    for(int i=0;i<frame_num;i++){
    	if(i%8<4){
    		send_fixed_1024(send_addr, i, i * 1024, len);
    		usleep(100);
    		send_addr += 1024;
    		send_addr = check_addr(send_addr);
    	}
    	else {
    		send_fixed_1024(send_addr2, i, i * 1024, len);
    		usleep(100);
    		send_addr2 +=1024;
    		send_addr2 = check_addr2(send_addr2);
    	}


    }
//    cache_cnt++;
//	if(cache_cnt==4) cache_cnt=0;

    xil_printf("send_frame_data address : %8x \r\n",start_addr);
    return 0;
}

 

int sensor_stream_en(u8 sel, u8 test, u8 int_exp_en)
{
    // gmax2518_cfg[0] = 0xa3;
    // sensor_spi_write_burst(sel, 0,1);

    if(test==1){
		if(int_exp_en==0)
			sensor_spi_write(sel,0,0x83);
		else
			sensor_spi_write(sel,0,0xa3);
    }
    else
    {
		if(int_exp_en==0)
			sensor_spi_write(sel,0,0x03);
		else
			sensor_spi_write(sel,0,0x23);

    }
    usleep(200000); 

    return 0;
}

void sensor_stream_en_all(u8 test,u8 sel,u8 int_exp_en){
    
    if(sel==1 || sel ==3){
        sensor_stream_en(SENSOR_A, test,int_exp_en);
        xil_printf("sensor a stream_en!\r\n");
    }
 
    if(sel==2 || sel==3){        
        sensor_stream_en(SENSOR_B, test,int_exp_en);
        xil_printf("sensor b stream_en!\r\n");
    }
    if(test==1)
         xil_printf("TEST IMG EN!\r\n");
}

int sensor_spi_cfg(u8 sel)
{
    u16 reg_frame_num = 1;
// "bit5:曝光模式: 1=内部曝光(inte), 0=外部曝光(TEXP1/TEXP2 引脚)
// bit1：stream_en
// BIT7: TEST_IMG_EN "
    
    sensor_spi_write(sel,0,0x00);
    
// "bit0:数据位宽: 0=10bit, 1=12bit
// bit1: 0-mono sensor  1-color sendor
// bit4:flip_h
// bit7:HDR_EN"

    sensor_spi_write(sel,1,0x04);

    sensor_spi_write(sel,2,0x00);//EXP0_F

    sensor_spi_write(sel,3,0x10);//EXP0_C
    sensor_spi_write(sel,4,0x04);//EXP0_C
    sensor_spi_write(sel,5,0x00);//EXP0_C
 
    // sensor_spi_write(6,0x01);//一次帧请求连续输出的帧数 低字节

    sensor_spi_write(sel,6,reg_frame_num&0xff);
    sensor_spi_write(sel,7,reg_frame_num>>8);
  
    //"Minimum readout rows for frame readout.This registers can be
    // used to limit the frame rate."
//    sensor_spi_write(sel,14,0x61);
//    sensor_spi_write(sel,15,0x19);

//    sensor_spi_write(sel,16,0x00);//Number of readout rows for EB window
//    sensor_spi_write(sel,17,0xc0);//输出通道数选择
    
   sensor_spi_write(sel,160,0xa8); //LINE_U_LENGTH
    // sensor_spi_write(160,0x00); //LINE_U_LENGTH
     sensor_spi_write(sel,161,0x02); //LINE_U_LENGTH

//Nline=1;
//T_clk_pix = 1000/96= 10.4167ns;
//Tline= Nline x LINE_U_LENGTH x T_clk_pix = 1 x 168(a8) x 10.4167 = 1750ns

//exp_time = EXP0_C x Tline + min(exp0_f x 4 x Nline x T_clk_pix, Tline - T_clk_pix) + 636 x T_clk_pix
//		   = EXP0_C x 1750ns + min( 4 x 4 x 1 x 10.4167 , 1750ns - 10.4167ns) + 636x 10.4167ns
//    	   = EXP0_C x 1750ns + min(	166.66ns ,1,739.58ns) + 6,625
//         = EXP0_C x 1750ns + 6,791.66ns
//         = EXP0_C x 1.75us + 6.79us

//    sensor_spi_write(sel,162,0x20); //tdig0
//    sensor_spi_write(sel,163,0x1e); //tdig1
    
//    sensor_spi_write(sel,181,0x00);  //PGA_GAIN_BOT
//    sensor_spi_write(sel,182,0x00);  //PGA_GAIN_TOP

//    sensor_spi_write(sel,207,0x60);  //PLL_MULT
//
//    sensor_spi_write(sel,211,0x38);  //DOFF_ODD DOFF_EVEN
//    sensor_spi_write(sel,212,0x7c);  //DOFF_ODD DOFF_EVEN
//    sensor_spi_write(sel,213,0x0e);  //DOFF_ODD DOFF_EVEN

//    sensor_spi_write(sel,214,0xDF);  //Training Pattern
//    sensor_spi_write(sel,215,0x0D);  //Training Pattern
//    sensor_spi_write(sel,216,0xE3);  //Training Pattern
//
//    sensor_spi_write(sel,224,0x65);  //Training Pattern
//    sensor_spi_write(234,0x14);  //?
//    sensor_spi_write(236,0x0D);  //?
//    sensor_spi_write(238,0x09);  //?
//    sensor_spi_write(243,0xE8);  //?

    return 0;
}
void sensor_spi_cfg_all (u8 sel){
    
    if(sel==1 || sel ==3){

        sensor_spi_cfg(SENSOR_A);
        xil_printf("config sensor a done!\r\n");
    }
 
    if(sel==2 || sel==3){        

        sensor_spi_cfg(SENSOR_B);
        xil_printf("config sensor b done!\r\n");
    }
    
    
}

void test_img(void){
	u32 base_addr = 0x10000000;
	u16 img_data = 0;

	for(int row=0;row<4096;row++){
		img_data = row;
		for(int len=0;len<148*32;len++){
			Xil_Out16(base_addr,img_data);
			base_addr=base_addr+2;
			img_data++;
		}

	}

}

/* ============ 畸变校正多项式系数加载 ============ */
#define FAC_DDR_BASE_ADDR   0x0F000000u

/*
 * 将由 CSV 模型转换得到的 Q8.16 多项式系数表写入 DDR 0x0F000000,
 * 供 PL 端 m_axi_full_fac 按 y 行读取 (每行 16 个 32bit 系数: dx0~dx7, dy0~dy7)。
 * 系数表见 fac_coeff_q8_16.h, 共 3648 行 x 16 字 = 58368 字 (233472 字节)。
 */
void fac_load_to_ddr(void)
{
    const u32 total = FAC_COEFF_ROW_NUM * FAC_COEFF_PER_ROW;

    memcpy((void *)FAC_DDR_BASE_ADDR, fac_coeff_q8_16, total * sizeof(u32));
    Xil_DCacheFlushRange((UINTPTR)FAC_DDR_BASE_ADDR, total * sizeof(u32));

    xil_printf("fac_load_to_ddr: 0x%08X, %d words\r\n",
               FAC_DDR_BASE_ADDR, total);
}
void print_spi_reg(void){
	for(u32 i=0;i<256;i++){
//		spi_buf_a[i] = spi_rd(SENSOR_A,i);
		xil_printf("addr %2x : %2x\r\n",i,spi_rd(SENSOR_A,i));
	}
}
/* ============ main ============ */

int main(void)
{
	u32 cnt_trig;
	u8 sensor_sel = 1;
    u8 sensor_test = 0;
    u8 int_exp_en = 0;
    u32 i,j;
    u8 spi_buf_a[256];
    u8 spi_buf_b[256];
    u32 usb_rd_buf[1024];
    // u8 cache_sel;
	init_platform();





    rb1_wr(REG_W2,1);//close undistort
	/* 加载畸变校正多项式系数到 DDR 0x0F000000, 供 PL 使用 */
	fac_load_to_ddr();



//    	ws2812b_init();
//    	xil_printf("MIO_PIN_49=%08X DIRM_1=%08X OEN_1=%08X\r\n",
//    	    *(volatile u32 *)0xF80007C4u,
//    	    *(volatile u32 *)0xE000A244u,
//    	    *(volatile u32 *)0xE000A248u);
//    	while (1) {
//    	    xil_printf("HIGH\r\n");
//    	    *(volatile u32 *)0xE000A00C = 0x00020002u;   /* MIO49 高 */
//    	    sleep(3);
//    	    xil_printf("LOW\r\n");
//    	    *(volatile u32 *)0xE000A00C = 0x00020000u;   /* MIO49 低 */
//    	    sleep(3);
//    	}
//
//
//    	while (1) {
//
//        	ws2812b_test_scan();     /* 循环扫 5 组: 老WS2812B / V5 / SK6812 / 32bit RGBW×2 */
//    	    sleep(1);
//    	}

//    	Xil_Out32(0x43d00000,0x11223344);
//    	Xil_Out32(0x43d00004,0x11223345);
//    	Xil_Out32(0x43d00008,0x11223346);

//    	for(u32 i=0;i<1024;i++){
//    		Xil_In32(0x43c00000);
//    	}
//for(i=0;i<4096;i++){
//	Xil_In32(0x43d00000+i*4);
//}
//    	Xil_In32(0x43d00000);
//    	Xil_In32(0x43d00004);
//    	Xil_In32(0x43d00008);


    xil_printf("\r\n---HELLO ---\r\n");

//    Xil_DCacheDisable();
//    sleep(1);
//    lwip_init_system();
//    sleep(1);

//    test_img();
//    while(1){
//    	send_frame_data();
//    	sleep(1);
//    }

//    ddr_init_pattern(DDR_BASE_ADDR, 4096*32*148);

    //1. pwr on
    gmax2518_pwr_on();
    sleep(3);

    //reset sensor (A/B 由 reg_camera_control bit2 控制)
    cam_ctrl_trig_all(sensor_sel, CAM_CTRL_SENSOR_RST);
    sleep(1);

    //2. 通过 SPI 窗口逐项写入 gmax2518_cfg[256] (原 RB2 镜像载入)
    sensor_cfg_table_all(sensor_sel);

    //3. 关键寄存器配置 (覆盖整表中的同名项)
    sensor_spi_cfg_all(sensor_sel);

    //4. 开流 stream_en = 1
    sensor_stream_en_all(sensor_test,sensor_sel,int_exp_en);
    sleep(1);

    //    for(j=0;j<10000000;j++){
    //		for(i=0;i<256;i++){
    //			spi_buf_a[i] = spi_rd(SENSOR_A,i);
    //		}
    //
//    		for(i=0;i<256;i++){
//    			spi_buf_b[i] = spi_rd(SENSOR_B,i);
//    		}
    //		sleep(1);
    //    }


    //5. training start
    sensor_training_start(SENSOR_A);
    sensor_training_start(SENSOR_B);

    //6. set register: 图像行数 = 4096
    sensor_set_window_y(SENSOR_A, 6, 4096);
    sensor_set_window_y(SENSOR_B, 6, 4096);
    sensor_set_texp(SENSOR_A,5000);
    sensor_set_texp(SENSOR_B,5000);
    sensor_set_fps(SENSOR_A,30);
    sensor_set_fps(SENSOR_B,30);
    set_x_win(SENSOR_A,0,4096);
    set_x_win(SENSOR_B,0,4096);

    set_img_merge(SENSOR_A,1);
    set_img_merge(SENSOR_B,1);


    cnt_trig=0;
    u32 rd_ddr_frame = 0;
//    while (1) {
//		 Xil_DCacheInvalidate();
//    }
    cam_ctrl_trig_all(sensor_sel, CAM_CTRL_CONT_FRAME);
    print_spi_reg();

    while (1) {

//    	write_usb_test(1024);

//    	read_usb_test();
        //4. frame req
        rd_ddr_frame = Xil_In32(PSRW_RO8);
//        if(ps_wr_addr >= ps_rd_addr+IMG_BYTE_NUM){
//            send_frame_data(ps_rd_addr);

//    	cam_ctrl_trig_all(sensor_sel, CAM_CTRL_FRAME_REQ);

//		sleep(1);


//        if(rd_ddr_frame==cnt_trig){
//				send_frame_data(0x30000000);
//        		send_frame_data2(cnt_trig);
        		cnt_trig++;

//        	cam_ctrl_trig_all(sensor_sel, CAM_CTRL_FRAME_REQ);
//    		cnt_trig++;
    		xil_printf("frame tirg :%d\r\n",cnt_trig);
//        }

//    		usleep(100000);
//    		sleep(1);
//        }
         
//		
//		if(cnt_trig%2==0){
// 		   sensor_set_window_y(SENSOR_A, 6, 4096);
// 		   sensor_set_window_y(SENSOR_B, 6, 4096);
// 		   cam_ctrl_trig_all(sensor_sel, CAM_CTRL_CONT_FRAME);
//		}
//		else {
//			sensor_set_window_y(SENSOR_A, 6, 2048);
// 		    sensor_set_window_y(SENSOR_B, 6, 2048);
// 		    cam_ctrl_trig_all(sensor_sel, CAM_CTRL_CONT_FRAME);
//		}


        usleep(200000);

    }
    return 0;
}
