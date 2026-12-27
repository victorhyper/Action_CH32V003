#!/usr/bin/env python3
"""Offline frame encoder/status decoder. Does not access hardware."""
import argparse,json,struct
COMMANDS={'hello':1,'heartbeat':2,'set':3,'stop':4,'status':5,'clear':6}
STATES=['BOOT_SAFE','SELFTEST','SELFTEST_FAULT','WAIT_MASTER','SLAVE_ACTIVE','SLAVE_FAILSAFE','SLAVE_HW_FAULT']
def crc8(data):
    value=0
    for byte in data:
        value^=byte
        for _ in range(8):value=((value<<1)^ (7 if value&128 else 0))&255
    return value

def encode(node,command,seq,motors=(0,0),servos=(1500,1500)):
    if node not in (1,2) or not 0<=seq<=255:raise ValueError('node must be 1/2; seq must be 0..255')
    if command not in COMMANDS:raise ValueError('unknown command')
    frame=bytearray([0xA5,0x5A,1,node,COMMANDS[command],seq]+[0]*10)
    if command=='set':
        if len(motors)!=2 or any(not -100<=m<=100 for m in motors):raise ValueError('motors must be -100..100 percent')
        if len(servos)!=2 or any(s!=0 and not 1000<=s<=2000 for s in servos):raise ValueError('servos must be 0 or 1000..2000 us')
        frame[6:12]=struct.pack('<bbHH',*motors,*servos)
    frame[15]=crc8(frame[:15]);return bytes(frame)

def decode_status(data):
    if len(data)!=24 or data[:3]!=bytes([0x5A,0xA5,1]) or data[3] not in (1,2) or data[4]>=len(STATES) or crc8(data[:23])!=data[23]:raise ValueError('invalid status length/header/node/state/CRC')
    return {'node':data[3],'state':STATES[data[4]],'slave_latched':bool(data[5]&1),'timeout':bool(data[5]&2),'hardware_fault':bool(data[5]&4),'adc_available':bool(data[5]&8),'faultFlags':int.from_bytes(data[6:8],'little'),'last_seq':data[8],'selftest_step':data[9],'motors_percent':list(struct.unpack('<bb',data[10:12])),'servos_us':list(struct.unpack('<HH',data[12:16])),'current_raw':list(struct.unpack('<HH',data[16:20])),'latched_hw_faults':int.from_bytes(data[20:22],'little'),'firmware_revision':data[22]}

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('command',choices=[*COMMANDS,'decode']);p.add_argument('--node',type=int,default=1);p.add_argument('--seq',type=int,default=1);p.add_argument('--motors',nargs=2,type=int,default=[0,0]);p.add_argument('--servos',nargs=2,type=int,default=[1500,1500]);p.add_argument('--hex',default='');a=p.parse_args()
    try:
        if a.command=='decode':print(json.dumps(decode_status(bytes.fromhex(a.hex)),indent=2))
        else:print(encode(a.node,a.command,a.seq,a.motors,a.servos).hex(' '))
    except ValueError as error:p.error(str(error))
