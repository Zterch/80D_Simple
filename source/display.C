
#include "include\includes.h"




volatile uchar key_val = 0; // 专门用来存键值，主循环只认它

uchar *Ptr_Send = 0;  /*发送字符串指针*/
uint SendCount = 0;   /*串口发送字节计数*/
volatile uchar busy = 0;       /*串口发送字节串完毕标志，=1 未完成=0已完成*/
volatile uint RevCount = 0;    /*串口接收字节计数*/
 
volatile  uchar idata rinterrupt=rinterrupt_No; 
volatile  uchar idata rinterrupt_ld=rinterrupt_No;	  
volatile uchar idata rbuf[13];




/*
================================================================================
* Name        : UART0_Init( )
* Description : Initialize the UART0, baudrate
* Input       : None
* Output      : None
* Note        : None
================================================================================
*/

void UART0_Init( void )
{ 
	 /*SCON0 = 0x50;
		SCON0 是 UART0 的控制寄存器。
		0x50 = 0101 0000B：
		SM0=0, SM1=1：UART0 工作在 模式1，即 8 位 UART，10 位一帧：起始位 + 8 数据位 + 停止位。
		REN=1：允许接收。
		SM2=0：普通多机/校验相关位关闭。
		TI0/RI0=0：发送/接收中断标志先清零。*/
   SCON0   = 0x50;                      // SCON0: mode 1, 8-bit UART, enable RX   配成 模式1：8位异步串口，1起始+8数据+1停止，无校验，允许接收；
   
	/*TMOD |= 0x20;
		TMOD 是定时器模式寄存器。
		0x20 = 0010 0000B，设置的是 Timer1：
		M1=1, M0=0：Timer1 工作在 模式2：8位自动重装载。
		C/T1=0：Timer1 用内部时钟计数，不是外部计数。
		GATE1=0：非门控。*/
	 TMOD   |= 0x20;                      // TMOD: timer 1, mode 2, 8-bit reload    用 Timer1 模式2 做波特率发生器，并且使能 UART0 中断。
   TH1     = 256-(SYSCLK/BAUDRATE/16);  // set Timer1 reload value for baudrate
   TR1     = 1;                         // start Timer1
   CKCON   = 0x10;                      // Timer1 uses SYSCLK as time base
   PCON   |= 0x80;                      // SMOD00 = 1 
   TI0     = 1;                         // Indicate TX0 ready
   IE     |= 0x10;
				  
}
/*
static UART0_ISR( void ) interrupt 4
{  
   EA = 0;
    if( SCON0 & ( 1<<1 ) )
    {
        //TX ok
        SCON0 &= ~( 1<<1 );
		if( SendCount != 0 )
		{
		 	SBUF0 = *Ptr_Send++;
			SendCount--;
			busy = 1;
		} 
		else
		{
		 	busy = 0;
		}

    }
    else if( SCON0 & ( 1<<0 ) )
    { 
       //RX ok
        SCON0 &= ~( 1<<0 );
        rbuf[RevCount] = SBUF0;
		if(rbuf[0]==0x5a)					
		  RevCount++;		
		if(RevCount==9)
		{
		  if (rbuf[0]==0x5A&&rbuf[1]==0xa5&&rbuf[2]==0x06&&rbuf[3]==0x83&&rbuf[4]==0x00&&rbuf[6]==0x01&&rbuf[7]==0x00){
		     if(rbuf[5]==0x50)
			 	rinterrupt = rinterrupt_Yes;
		     if(rbuf[5]==0x51)
			 	rinterrupt_ld = rinterrupt_Yes;
			 RevCount=0;
		  }
		}else if(RevCount==13)
		{
		  if (rbuf[0]==0x5A&&rbuf[1]==0xa5&&rbuf[2]==0x0a&&rbuf[3]==0x81&&rbuf[4]==0x20&&rbuf[5]==0x07){
		     real_time_flag=1;
			 RevCount=0;
		  }
		}else if(RevCount>13){
			 RevCount=0;
			 rbuf[0]=0x00;
		}
		  
    }
	EA = 1;
}
*/

/*zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzterch*/
static UART0_ISR(void) interrupt 4
{
    if (SCON0 & 0x02)
    {
        SCON0 &= ~0x02;
        if (SendCount != 0)
        {
            SBUF0 = *Ptr_Send++;
            SendCount--;
            busy = 1;
        }
        else busy = 0;
    }
    if (SCON0 & 0x01)
    {
        SCON0 &= ~0x01;
        ScreenRxByte(SBUF0);
    }
}

// 多字节打包发送
void UART0_Send( unsigned char *buf, unsigned int size ) 
{
    if (size == 0) return;
    
    while( busy ); 
    Ptr_Send = buf;
    SendCount = size;
    busy = 1; 

    SBUF0 = *Ptr_Send++; 
    SendCount--;
    
    while( busy ); 
}
/*zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzterch*/
void UART0_Senddata(unsigned char buf)
{
	while( busy );
	SBUF0 = buf;
	SendCount = 0;
	busy = 1;       //标记为忙状态。这一步很关键，它和中断配合完成同步。
	while( busy );  //等待发送完成。中断触发后，busy 被清 0，这里才退出。
}

/*
void UART0_Send( unsigned char *buf, unsigned int size )
{
	while( busy );
	Ptr_Send = buf;
	SendCount = size;
	SCON0 |= ( 1<<1 );
	while( busy );
}*/

/*
把数据写入 UART0 的发送缓冲寄存器。写这一下，硬件就开始发送了：
起始位
8 位数据（从 LSB 到 MSB）
停止位
发送完成后，硬件自动把 TI0 置 1，触发中断。*/

void read_realtime(void)
{
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
  UART0_Senddata(0x03);
	UART0_Senddata(0x81);
	UART0_Senddata(0x20);
	UART0_Senddata(0x07);

}

/*帧头       ： 2字节  固定为0x5AA5
 *数据长度   ： 1字节  指令+数据+校验的字节数目
 *指令       ： 1字节  0x82写 0x83读
 *数据       ： 最大249字节
 *指令和数据的CRC校验（可选） 2字节  CRC-16(x16+x15+x2+1)
/*DGUS屏采用变量驱动模式工作，屏的工作模式和GUI的状态完全由数据变量来控制。因此，串口指令也只需
要对变量进行读、写即可，指令集非常简单，用户只需用到82/83指令即可。*/

//向迪文屏的系统参数寄存器（页0x03，地址0x00）写入数值0x07，命令屏幕切换到ID为0x07的页面。
void change_picture(uchar pic_id)//5a a5 07 82 00 84 5a 01 00 01
{
	/*
	UART0_Senddata(0x5a); //指令头
	UART0_Senddata(0xa5);	//指令头
    UART0_Senddata(0x07);  //数据长度
	//下发：寄存器页面ID（0x00-0x08）+寄存器地址(0x00-0xFF)+写入的数据
	UART0_Senddata(0x82); // 写指令
	UART0_Senddata(0x00); //变量地址高字节
	UART0_Senddata(0x84); //变量地址低字节
	UART0_Senddata(0x5a); //启动页面处理
	UART0_Senddata(0x01);	
	UART0_Senddata(0x00);
	UART0_Senddata(pic_id);*/
  // 1. 先用常量把数组填满，最后一个字节先填 0x00
    unsigned char cmd[10] = {0x5A, 0xA5, 0x07, 0x82, 0x00, 0x84, 0x5A, 0x01, 0x00, 0x00};
    
    // 2. 再把变量 pic_id 赋给数组的最后一个元素
    cmd[9] = pic_id; 
    
    // 3. 一次性发送出去
    UART0_Send(cmd, 10);


}

void Display_Frequency_left ( uchar FrequencyByte )
{
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x05);
	UART0_Senddata(0x82);
	UART0_Senddata(0x30);
	UART0_Senddata(0x20);			
	UART0_Senddata(FrequencyByte/10+0x30);			
	UART0_Senddata(FrequencyByte%10+0x30);									
																																																					
}

 void Display_Energy_left ( uchar EnergyByte )
{
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x06);
	UART0_Senddata(0x82);
	UART0_Senddata(0x30);
	UART0_Senddata(0x30);		
	UART0_Senddata(EnergyByte/10+0x30);
	UART0_Send(".",1);
	UART0_Senddata(EnergyByte%10+0x30);				
						
}
/*
void Display_power_left ( uint EnergyByte )
{

	
	if(EnergyByte>=1000){
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x07);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x10);		
	UART0_Senddata(EnergyByte/1000+0x30);				
	UART0_Senddata(EnergyByte%1000/100+0x30);
	UART0_Senddata(EnergyByte%100/10+0x30);
	UART0_Send(" ",1);
	}else{
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x07);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x10);		
	UART0_Senddata(EnergyByte/100+0x30);				
	UART0_Senddata(EnergyByte%100/10+0x30);
	UART0_Send(".",1);
	UART0_Senddata(EnergyByte%10+0x30);	
	}					
}	*/

void Display_power_left ( uint EnergyByte )
{

	
	if(EnergyByte>=1000){
	  EnergyByte=1000;
	}

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x07);
	UART0_Senddata(0x82);
	UART0_Senddata(0x30);
	UART0_Senddata(0x10);	
  if(EnergyByte==1000){		
	  UART0_Senddata(EnergyByte/1000+0x30);		
		UART0_Senddata(EnergyByte%1000/100+0x30);		
		UART0_Senddata(EnergyByte%100/10+0x30);
		UART0_Send(" ",1);
	}	
	else if(EnergyByte>=100){		
	    UART0_Senddata(EnergyByte/100+0x30);			
		UART0_Senddata(EnergyByte%100/10+0x30);
		UART0_Send(".",1);
		UART0_Senddata(EnergyByte%10+0x30);	
	}else{
	    UART0_Senddata(EnergyByte%100/10+0x30);
		UART0_Send(".",1);
		UART0_Senddata(EnergyByte%10+0x30);	
		UART0_Send(" ",1);

	}
					
}


#if 0 /* Uncalled legacy UI: no C call sites. */
void Display_Frequency_right ( uchar FrequencyByte )
{
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x05);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x60);			
	UART0_Senddata(FrequencyByte/10+0x30);			
	UART0_Senddata(FrequencyByte%10+0x30);									
																																																					
}
#endif


 void Display_Energy_right ( uchar EnergyByte )
{
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x06);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x70);		
	UART0_Senddata(EnergyByte/10+0x30);
	UART0_Send(".",1);
	UART0_Senddata(EnergyByte%10+0x30);				
						
}
/*
void Display_power_right ( uint EnergyByte )
{

	if(EnergyByte>=1000){
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x07);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x40);		
	UART0_Senddata(EnergyByte/1000+0x30);				
	UART0_Senddata(EnergyByte%1000/100+0x30);
	UART0_Senddata(EnergyByte%100/10+0x30);
	UART0_Send(" ",1);
	}else{
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x07);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x40);		
	UART0_Senddata(EnergyByte/100+0x30);				
	UART0_Senddata(EnergyByte%100/10+0x30);
	UART0_Send(".",1);
	UART0_Senddata(EnergyByte%10+0x30);	
	}
						
}	  */

void Display_power_right ( uint EnergyByte )
{
	if(EnergyByte>=1000){
	  EnergyByte=1000;
	}

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x07);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x40);	
  if(EnergyByte==1000){		
	  UART0_Senddata(EnergyByte/1000+0x30);		
		UART0_Senddata(EnergyByte%1000/100+0x30);		
		UART0_Senddata(EnergyByte%100/10+0x30);
		UART0_Send(" ",1);
	}	
	else if(EnergyByte>=100){		
	    UART0_Senddata(EnergyByte/100+0x30);			
		UART0_Senddata(EnergyByte%100/10+0x30);
		UART0_Send(".",1);
		UART0_Senddata(EnergyByte%10+0x30);	
	}else{
	    UART0_Senddata(EnergyByte%100/10+0x30);
		UART0_Send(".",1);
		UART0_Senddata(EnergyByte%10+0x30);	
		UART0_Send(" ",1);

	}

						
}



void Show_DaiJi_Status(void)
{
    // 基础框架：5A A5 长度 82 10 32
    UART0_Senddata(0x5A);
    UART0_Senddata(0xA5);
    UART0_Senddata(14 + 3); // 长度 = 14数据 + 3控制字
    UART0_Senddata(0x82);
    UART0_Senddata(0x10);
    UART0_Senddata(0x32);
    
    // 1. 手动发送“待”字的 GBK 编码
    UART0_Senddata(0xB4);
    UART0_Senddata(0xFD);
    
    // 2. 发送剩下的“机状态”和空格
    UART0_Send("机状态      ", 12); 
}
/*ZZZZZZZZZZZZZZZZZZZZZZZZZZterch***********/
void Show_IntoDaiJi_Status(void)
{
    // 基础框架：5A A5 长度 82 10 32
    UART0_Senddata(0x5A);
    UART0_Senddata(0xA5);
    UART0_Senddata(14 + 3); // 长度 = 14数据 + 3控制字
    UART0_Senddata(0x82);
    UART0_Senddata(0x10);
    UART0_Senddata(0x32);
    
		UART0_Send("进入",4);
		UART0_Senddata(0xB4);//待
		UART0_Senddata(0xFD);
		UART0_Send("机状态  ",8);
}

void Show_IntoZhunBei_Status(void)
{
    // 基础框架：5A A5 长度 82 10 32
    UART0_Senddata(0x5A);
    UART0_Senddata(0xA5);
    UART0_Senddata(14 + 3); // 长度 = 14数据 + 3控制字
    UART0_Senddata(0x82);
    UART0_Senddata(0x10);
    UART0_Senddata(0x32);
    
		UART0_Send("进入准备状态  ",14);
}
/*ZZZZZZZZZZZZZZZZZZZZZZZZZZterch***********/
void fnShowdaiji(void)
{
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);
	UART0_Send("进入",4);
	UART0_Senddata(0xB4);//待
	UART0_Senddata(0xFD);
  	UART0_Send("机状态  ",8);

}


#if 0 /* Uncalled legacy UI: no C call sites. */
void fnShowzhunbei(void)
{
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);
	UART0_Send("进入准备状态  ",14);

}
#endif


void MF_1fnshow(void){

  UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
  UART0_Senddata(17);
	UART0_Senddata(0x82);
	UART0_Senddata(0x10);
	UART0_Senddata(0x00);
	
	/*if(rbuf[8]==0x51){
	  if(gzall_flag)
	    UART0_Send("    光闸  打开",14);
	  else 
	    UART0_Send("    光闸  关闭",14);
	}else if(rbuf[8]==0x52){
	  if(fls_flag)
	    UART0_Send("指示光    闪烁",14);
	  else 
	    UART0_Send("指示光    恒亮",14);
	}*/ 
	if(rbuf[8]==0x53){
	  if(yr_flag)
	    UART0_Send("  预燃        ",14);
	  else 
	    UART0_Send("不预燃        ",14);
	}else if(rbuf[8]==0x54){
	    UART0_Send("指示光亮度调节",14);
	}else if(rbuf[8]==0x55){
	  if(jdq_flag)
	    UART0_Send("继电器    闭合",14);
	  else 
	    UART0_Send("继电器    断开",14);
	}else if(rbuf[8]==0x56){
	  
	  if(onf_flag){
		  UART0_Send("RF正常写入    ",14);
		}else{
		  UART0_Send("RF异常        ",14);
		} 

	}else if(rbuf[8]==0x57){
	  if(jsy_flag){
	    if(onf_flag){
		  UART0_Send("RF正常读取    ",14);
		}else{
		  UART0_Send("RF异常        ",14);
		} 		
	  }
	  else{ 
	    if(onf_flag){
		  UART0_Send("RF正常写入    ",14);
		}else{
		  UART0_Send("RF异常        ",14);
		} 
	  }
	}
}

/*
void fnShowStatus(void)
{	   
	P6status=P6;
	P5status=P5;
	P4status=P4;

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(107);	 //数据+指令每次不得大于256
	UART0_Senddata(0x82);
	UART0_Senddata(0x06);
	UART0_Senddata(0x00);
	UART0_Send("SDY_A:---",9);
	UART0_Senddata(SDY_A|0x30);
	UART0_Send("    ",4);
	UART0_Send("SDY_B:---",9);
	UART0_Senddata(SDY_B|0x30);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x0A);


	UART0_Send("SWGZ0:---",9);
	UART0_Senddata(SWGZ0|0x30);
	UART0_Send("    ",4);
	UART0_Send("COVER:---",9);
	UART0_Senddata(COVER|0x30);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x0A);

	UART0_Send("SJTA0:---",9);
	UART0_Senddata(SJTA0|0x30);
	UART0_Send("    ",4);
	UART0_Send("SJTA1:---",9);
	UART0_Senddata(SJTA1|0x30);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x0A);


	UART0_Send("SGX:-----",9);
	UART0_Senddata(SGX|0x30);
	UART0_Send("    ",4);
	UART0_Send("SLS:-----",9);
	UART0_Senddata(SLS|0x30);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x0A);

	Delay (500);

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(133);
	UART0_Senddata(0x82);
	UART0_Senddata(0x06);
	UART0_Senddata(0xB0);

	UART0_Send("SYR_A:---",9);
	UART0_Senddata(SYR_A|0x30);
	UART0_Send("    ",4);
	UART0_Send("SYR_B:---",9);
	UART0_Senddata(SYR_B|0x30);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x0A);

	UART0_Send("SDWA:----",9);
	UART0_Senddata(SDWA|0x30);
	UART0_Send("    ",4);
	UART0_Send("SGWA:----",9);
	UART0_Senddata(SGWA|0x30);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x0A);

	UART0_Send("SDWB:----",9);
	UART0_Senddata(SDWB|0x30);
	UART0_Send("    ",4);
	UART0_Send("SGWB:----",9);
	UART0_Senddata(SGWB|0x30);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x0A);


	UART0_Send("SLQSL_A:-",9);
	UART0_Senddata(SLQSL_A|0x30);
	UART0_Send("    ",4);
	UART0_Send("SLQSL_B:-",9);
	UART0_Senddata(SLQSL_B|0x30);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x0A);

	UART0_Send("KAIHUAN:-",9);
	UART0_Senddata(KAIHUAN|0x30);
	UART0_Send("    ",4);
	UART0_Send("SYM:-----",9);
	UART0_Senddata(SYM|0x30);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x0A);


}*/
// 通用发送 0 或 1 的小函数
void Send_Status_Byte(uint vp_addr, uchar state)
{
    UART0_Senddata(0x5a);
    UART0_Senddata(0xa5);
    UART0_Senddata(0x05);
    UART0_Senddata(0x82);
    UART0_Senddata(vp_addr / 256);
    UART0_Senddata(vp_addr % 256);
    UART0_Senddata(0x00);
    UART0_Senddata(state); // 发送 0 或 1
}

void fnShowStatus(void)
{
    // 必须先读取引脚状态到缓存变量
    P6status = P6;
    P5status = P5;
    P4status = P4;

    // 逐个发送状态（如果引脚为1，则发1；如果是0，则发0）
    Send_Status_Byte(VP_POV,    SDY_A);
    Send_Status_Byte(VP_POT,    SDY_B);
    Send_Status_Byte(VP_STY,    SWGZ0);
    Send_Status_Byte(VP_STG,    COVER);
    Send_Status_Byte(VP_SGX,    SGX);
    Send_Status_Byte(VP_SLS,    SLS);
    Send_Status_Byte(VP_SYR,    SYR_A);
    Send_Status_Byte(VP_SJTA0,  SJTA0);
    Send_Status_Byte(VP_SJTA1,  SJTA1);
    Send_Status_Byte(VP_SJTB0,  SDWA);
    Send_Status_Byte(VP_SJTB1,  SGWA);
    Send_Status_Byte(VP_SLQSLA, SLQSL_A);
    Send_Status_Byte(VP_SLQSLB, SLQSL_B);
}


void Display_dianji_Fre(uchar cc )
{
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(5);
	UART0_Senddata(0x82);
	UART0_Senddata(0x09);
	UART0_Senddata(0x00);
	UART0_Senddata(0x00);
	UART0_Senddata(cc);

}

/*
void fnShowMaskByte (void)
{

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(13);
	UART0_Senddata(0x82);
	UART0_Senddata(0x09);
	UART0_Senddata(0x20);
	UART0_Senddata(MB_SLQSL_AB|0x30);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x0A);	
	UART0_Senddata(MB_ST_YC|0x30);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x0A);
	UART0_Senddata(MB_SDY_AB|0x30);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x0A);
	UART0_Senddata(MB_SLS|0x30);

	Delay (2000);


	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(13);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0A);
	UART0_Senddata(0x00);
	UART0_Senddata(MB_SYM|0x30);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x0A);	
	UART0_Senddata(MB_SYR_AB|0x30);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x0A);
	UART0_Senddata(MB_SGZ_ABW|0x30);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x0A);
	UART0_Senddata(MB_SGX|0x30);		


}
*/
void fnShowMaskByte (void)
{
    // 对应你新界面的 7 个方框
    // 注意：地址 0x1020~0x1026 是我上一轮建议的，如果你在DGUS里用了别的，请改成你的
    Send_Status_Byte(0x1020, MB_SYM); 
    Send_Status_Byte(0x1021, MB_SGX);
    Send_Status_Byte(0x1022, MB_SLS);
    Send_Status_Byte(0x1023, MB_SLQSL_AB);
    Send_Status_Byte(0x1024, MB_SDY_AB);
    Send_Status_Byte(0x1025, MB_ST_YC);   // 或 MB_SYM，看你的物理定义
    Send_Status_Byte(0x1026, MB_SYR_AB); /* Display the editable saved mask bit. */
}

void Display_feedback_volt(void )
{

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(5);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0B);
	UART0_Senddata(0x00);

	if (Flag_ShowFeedBack==Show_Enable)
	  UART0_Send("是",2);
	else 
	  UART0_Send("否",2);


}


void LCD_CycleCount(uint cc)
{
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(5);
	UART0_Senddata(0x82);
	UART0_Senddata(0x09);
	UART0_Senddata(0x10);
	UART0_Senddata(cc/256);
	UART0_Senddata(cc%256);


}

void fn_TotalPulseJoule(void){
    
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(7);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0b);
	UART0_Senddata(0x30);
	UART0_Senddata(TotalJoule_U/16777216);
	UART0_Senddata(TotalJoule_U%16777216/65536);
	UART0_Senddata(TotalJoule_U%65536/256);
	UART0_Senddata(TotalJoule_U%256);

	Delay (2000);

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(7);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0b);
	UART0_Senddata(0x10);
	UART0_Senddata(TotalPulse_U/16777216);
	UART0_Senddata(TotalPulse_U%16777216/65536);
	UART0_Senddata(TotalPulse_U%65536/256);
	UART0_Senddata(TotalPulse_U%256);

}


#if 0 /* Uncalled legacy UI: no C call sites. */
void Display_SetChangVolt_A(uint cc )
{
	
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(5);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0c);
	UART0_Senddata(0x30);
	UART0_Senddata(cc/256);
	UART0_Senddata(cc%256);

	
}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void Display_SetChangVolt_B(uint cc )
{
	
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(5);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0c);
	UART0_Senddata(0x40);
	UART0_Senddata(cc/256);
	UART0_Senddata(cc%256);
	
}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void MF_5Display_Frequency(uchar cc){

    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(5);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0c);
	UART0_Senddata(0x20);
	UART0_Senddata(0x00);
	UART0_Senddata(cc);
}
#endif





#if 0 /* Uncalled legacy UI: no C call sites. */
void fnshowDaiJi_JiaoZhun(void){
	uint tt;
    
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(17);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0c);
	UART0_Senddata(0x50);
	
	if(rbuf[8]==0x72){
	  if(jdq_flag)
	    UART0_Send("  继电器  打开",14);
	  else 
	    UART0_Send("  继电器  关闭",14);
	}
	else if(rbuf[8]==0x79){
	    UART0_Send("指示光亮度调节",14);

	}
	else if(rbuf[8]==0x7A){
		tt=Pulse_jiange*50;
	  UART0_Send("间隔： ",7);	
		UART0_Senddata(0x30+tt/1000);
		UART0_Send(".",1);
		UART0_Senddata(0x30+tt/100%10);	
		UART0_Send("ms  ",4);
// 	  if(fls_flag)
// 	    UART0_Send("指示光    闪烁",14);
// 	  else 
// 	    UART0_Send("指示光    恒亮",14);
	}
	else if(rbuf[8]==0x7B){
	  if(gzall_flag)
	    UART0_Send("    光闸  打开",14);
	  else 
	    UART0_Send("    光闸  关闭",14);
	}
	else if(rbuf[8]==0x7C){
	  if(one_orflag)
	    UART0_Send("    单腔  工作",14);
	  else 
	    UART0_Send("    多腔  工作",14);
	}
	else if(rbuf[8]==0x7D){
	  if(yra_flag)
	    UART0_Send("  A 腔    预燃",14);
	  else 
	    UART0_Send("  A 腔  未预燃",14);
	}
	else if(rbuf[8]==0x7F){
	  if(yrb_flag)
	    UART0_Send("  B 腔    预燃",14);
	  else 
	    UART0_Send("  B 腔  未预燃",14);
	}
	else if(rbuf[8]==0x7E){
	    UART0_Send("优先工作的腔",12);
		if (ucChoiceABlight==ALight)
			UART0_Send(" A",2);
		else if (ucChoiceABlight==BLight)
		    UART0_Send(" B",2);
	}
	
	else if(rbuf[8]==0x80){
		tt=Pulse_time*50;
	    UART0_Send("首脉宽:",7);	
		UART0_Senddata(0x30+tt/100);
		UART0_Senddata(0x30+tt/10%10);
		UART0_Senddata(0x30+tt%10);
		UART0_Send("us  ",4);	
	}							 

	else if(rbuf[8]==0x81){
	  UART0_Send("进入",4);
	  UART0_Senddata(0xB4);//待
	  UART0_Senddata(0xFD);
	  UART0_Send("机状态  ",8);
	}	
	else if(rbuf[8]==0x82)
	  UART0_Send("进入准备状态  ",14);
	
	else if(rbuf[8]==0x83){
		
	  if(double_pluse_flag)
	    UART0_Send("双脉冲模式    ",14);
	  else 
	    UART0_Send("单脉冲模式    ",14);
	}	
		else if(rbuf[8]==0x84){
		tt=Pulse_time2*50;
	    UART0_Send("次脉宽:",7);	
		UART0_Senddata(0x30+tt/100);
		UART0_Senddata(0x30+tt/10%10);
		UART0_Senddata(0x30+tt%10);
		UART0_Send("us  ",4);	
	}	


}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void fnshowzhiliao_JiaoZhun(void){

  UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
  UART0_Senddata(17);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0c);
	UART0_Senddata(0x50);   	
	if ( SJTA0==1&&SJTA1==0){
    UART0_Send("激光",4);
		UART0_Senddata(0xD5);//
		UART0_Senddata(0xFD);
		UART0_Send("在发射  ",8);
	}
    else
  	UART0_Send("进入准备状态  ",14);  	

}
#endif




#if 0 /* Uncalled legacy UI: no C call sites. */
void MF_5Display_FeedBackEnergyVoltA(uint cc){
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(5);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0c);
	UART0_Senddata(0x00);
	UART0_Senddata(cc/256);
	UART0_Senddata(cc%256);
}
#endif


#if 0 /* Uncalled legacy UI: no C call sites. */
void MF_5Display_FeedBackEnergyVoltB(uint cc){
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(5);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0c);
	UART0_Senddata(0x10);
	UART0_Senddata(cc/256);
	UART0_Senddata(cc%256);
}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void LCDqudong6_pinlv (  )
{	 

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(5);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x00);
	UART0_Senddata(0x00);
	UART0_Senddata(SetFrequency);										


}
#endif


#if 0 /* Uncalled legacy UI: no C call sites. */
void LCDqudong6_fankui (  )
{	

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(5);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x20);
	UART0_Senddata(uiEner_S/256);
	UART0_Senddata(uiEner_S%256);

}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void LCDqudong6_nengliang (  )
{	                                  


	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(5);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x10);
	UART0_Senddata(0x00);
	if( double_pluse_flag)
	{
		UART0_Senddata(SetEnergy_left*2);	
	}else
		UART0_Senddata(SetEnergy_left);									

}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void LCDqudong6_unsaved (  )
{	
					
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x30);
	UART0_Send("NO  SAVE",8);									
										
}
#endif

void LCDqudong6_saved (  )
{	

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x0b);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x30);
	UART0_Send("  SAVE! ",8);

} 


#if 0 /* Uncalled legacy UI: no C call sites. */
void LCDqudong6_double_only (  )
{	

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x0b);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x40);
	if( double_pluse_flag)
		UART0_Send("Double  ",8);	
	else
		UART0_Send("Single  ",8);

}
#endif
 


#if 0 /* Uncalled legacy UI: no C call sites. */
void LCDqudong6_AorB (  )
{	

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x0b);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x50);
	if( Ener_AB_flag)
		UART0_Send("B       ",8);	
	else
		UART0_Send("A       ",8);

}
#endif
 

#if 0 /* Uncalled legacy UI: no C call sites. */
void LCDqudong6_LorS (  )
{	

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x0b);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x60);
	if( long_short_pluse_flag)
		UART0_Send("Long    ",8);	
	else
		UART0_Send("Short   ",8);

}
#endif
 

void LCD_rf (  )
{	

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(93);
	UART0_Senddata(0x82);
	UART0_Senddata(0x08);
	UART0_Senddata(0x00);
	if(data_rf[0]==0x01&&data_rf[1]==0x01)
		UART0_Send("爱科凯能--1000u",15);
	else if(data_rf[0]==0x01&&data_rf[1]==0x02)
		UART0_Send("爱科凯能---500u",15);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x0A);
	UART0_Send("效期：",6);
  	UART0_Senddata(data_rf[2]/10+0x30);
	UART0_Senddata(data_rf[2]%10+0x30);
  	UART0_Senddata(data_rf[3]/10+0x30);
	UART0_Senddata(data_rf[3]%10+0x30);
	UART0_Senddata(data_rf[4]/10+0x30);
	UART0_Senddata(data_rf[4]%10+0x30);
	UART0_Senddata(data_rf[5]/10+0x30);
	UART0_Senddata(data_rf[5]%10+0x30);
	UART0_Send("----",4);
	UART0_Senddata(data_rf[6]/10+0x30);
	UART0_Senddata(data_rf[6]%10+0x30);
  	UART0_Senddata(data_rf[7]/10+0x30);
	UART0_Senddata(data_rf[7]%10+0x30);
	UART0_Senddata(data_rf[8]/10+0x30);
	UART0_Senddata(data_rf[8]%10+0x30);
	UART0_Senddata(data_rf[9]/10+0x30);
	UART0_Senddata(data_rf[9]%10+0x30);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x0A);
	UART0_Send("已用次数：",10);
  	UART0_Senddata(data_rf[10]/10+0x30);
	UART0_Senddata(data_rf[10]%10+0x30);
  	UART0_Send("剩余次数：",10);
  	UART0_Senddata(data_rf[11]/10+0x30);
	UART0_Senddata(data_rf[11]%10+0x30);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x0A);
	UART0_Send("传输能量：",10);
	UART0_Senddata(data_rf[12]/10+0x30);
	UART0_Senddata(data_rf[12]%10+0x30);
  	UART0_Senddata(data_rf[13]/10+0x30);
	UART0_Senddata(data_rf[13]%10+0x30);
	UART0_Senddata(data_rf[14]/10+0x30);
	UART0_Senddata(data_rf[14]%10+0x30);
	UART0_Senddata(data_rf[15]/10+0x30);
	UART0_Senddata(data_rf[15]%10+0x30);
	UART0_Send("J",1);

}

void MF_Display_2302(void){
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(33);
	UART0_Senddata(0x82);
	UART0_Senddata(0x08);
	UART0_Senddata(0xa0);
	UART0_Send("水温：",6);
	UART0_Senddata(temperature_SW/100+0x30);
	UART0_Senddata(temperature_SW%100/10+0x30);
	UART0_Send(".",1);
	UART0_Senddata(temperature_SW%10+0x30);
	UART0_Send("℃ ",2);
	UART0_Send("环境：",6);
	UART0_Senddata(temperature_HJ/100+0x30);
	UART0_Senddata(temperature_HJ%100/10+0x30);
	UART0_Send(".",1);
	UART0_Senddata(temperature_HJ%10+0x30);
	UART0_Send("℃ ",2);
	UART0_Senddata(humidity_HJ/100+0x30);
	UART0_Senddata(humidity_HJ%100/10+0x30);
	UART0_Send(".",1);
	UART0_Senddata(humidity_HJ%10+0x30);
	UART0_Send("RH",2);

}


#if 0 /* Uncalled legacy UI: no C call sites. */
void MF_Display_detectA(void){
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(5);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0C);
	UART0_Senddata(0x3A);
	detect_VA= detect_VA*0.28125;    //detect_VA*2.4/4096*4*120
	UART0_Senddata(detect_VA/256);
	UART0_Senddata(detect_VA%256);
}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void MF_Display_detectB(void){
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(5);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0C);
	UART0_Senddata(0x4A);
	detect_VB= detect_VB*0.28125;    //detect_VA*2.4/4096*4*120
	UART0_Senddata(detect_VB/256);
	UART0_Senddata(detect_VB%256);
}
#endif




#if 0 /* Uncalled legacy UI: no C call sites. */
void show_daiji_qiehuan(void){
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x15);
	UART0_Senddata(0x82);
	UART0_Senddata(0x01);
	UART0_Senddata(0x00);
	UART0_Senddata(0x00);
	UART0_Senddata(0x06);
    UART0_Senddata(0x00);
	UART0_Senddata(0x01);
	UART0_Senddata(0x00);
	UART0_Senddata(0x02);
	UART0_Senddata(684/256);
	UART0_Senddata(684%256);
    UART0_Senddata(207/256);
	UART0_Senddata(207%256);
	UART0_Senddata(800/256);
	UART0_Senddata(800%256);
	UART0_Senddata(435/256);
	UART0_Senddata(435%256);
	UART0_Senddata(684/256);
	UART0_Senddata(684%256);
    UART0_Senddata(207/256);
	UART0_Senddata(207%256);

}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void show_zhunbei_qiehuan(void){
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x15);
	UART0_Senddata(0x82);
	UART0_Senddata(0x01);
	UART0_Senddata(0x00);
	UART0_Senddata(0x00);
	UART0_Senddata(0x06);
    UART0_Senddata(0x00);
	UART0_Senddata(0x01);
	UART0_Senddata(0x00);
	UART0_Senddata(0x05);
	UART0_Senddata(684/256);
	UART0_Senddata(684%256);
    UART0_Senddata(207/256);
	UART0_Senddata(207%256);
	UART0_Senddata(800/256);
	UART0_Senddata(800%256);
	UART0_Senddata(435/256);
	UART0_Senddata(435%256);
	UART0_Senddata(684/256);
	UART0_Senddata(684%256);
    UART0_Senddata(207/256);
	UART0_Senddata(207%256);

}
#endif


void show_database_qiehuan ( uint cc ){
    
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x15);
	UART0_Senddata(0x82);
	UART0_Senddata(0x03);
	UART0_Senddata(0x00);
	UART0_Senddata(0x00);
	UART0_Senddata(0x06);
    UART0_Senddata(0x00);
	UART0_Senddata(0x01);
	UART0_Senddata(0x00);
	UART0_Senddata(12);
	UART0_Senddata(475/256);
	UART0_Senddata(475%256);
    UART0_Senddata(137/256);
	UART0_Senddata(137%256);
	UART0_Senddata(500/256);
	UART0_Senddata(500%256);
	UART0_Senddata(560/256);
	UART0_Senddata(560%256);
	UART0_Senddata(475/256);
	UART0_Senddata(475%256);
    UART0_Senddata(137/256);
	UART0_Senddata(137%256);
	Delay( 3000 );

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x15);
	UART0_Senddata(0x82);
	UART0_Senddata(0x03);
	UART0_Senddata(0x00);
	UART0_Senddata(0x00);
	UART0_Senddata(0x06);
    UART0_Senddata(0x00);
	UART0_Senddata(0x01);
	UART0_Senddata(0x00);
	UART0_Senddata(13);
	UART0_Senddata(475/256);
	UART0_Senddata(475%256);
    UART0_Senddata(137/256);
	UART0_Senddata(137%256);
	UART0_Senddata(500/256);
	UART0_Senddata(500%256);
	UART0_Senddata(160/256);
	UART0_Senddata(160%256);
	UART0_Senddata(475/256);
	UART0_Senddata(475%256);
    UART0_Senddata((137+79*cc)/256);
	UART0_Senddata((137+79*cc)%256);

}


#if 0 /* Uncalled legacy UI: no C call sites. */
void show_ldoff_qiehuan(void){
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x15);
	UART0_Senddata(0x82);
	UART0_Senddata(0x01);
	UART0_Senddata(0xC0);
	UART0_Senddata(0x00);
	UART0_Senddata(0x06);
    UART0_Senddata(0x00);
	UART0_Senddata(0x01);
	UART0_Senddata(0x00);
	UART0_Senddata(0x05);
	UART0_Senddata(12/256);
	UART0_Senddata(12%256);
    UART0_Senddata(520/256);
	UART0_Senddata(520%256);
	UART0_Senddata(156/256);
	UART0_Senddata(156%256);
	UART0_Senddata(578/256);
	UART0_Senddata(578%256);
	UART0_Senddata(12/256);
	UART0_Senddata(12%256);
    UART0_Senddata(520/256);
	UART0_Senddata(520%256);

}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void show_ldon_qiehuan(void){
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x15);
	UART0_Senddata(0x82);
	UART0_Senddata(0x01);
	UART0_Senddata(0xC0);
	UART0_Senddata(0x00);
	UART0_Senddata(0x06);
    UART0_Senddata(0x00);
	UART0_Senddata(0x01);
	UART0_Senddata(0x00);
	UART0_Senddata(0x02);
	UART0_Senddata(12/256);
	UART0_Senddata(12%256);
    UART0_Senddata(520/256);
	UART0_Senddata(520%256);
	UART0_Senddata(156/256);
	UART0_Senddata(156%256);
	UART0_Senddata(578/256);
	UART0_Senddata(578%256);
	UART0_Senddata(12/256);
	UART0_Senddata(12%256);
    UART0_Senddata(520/256);
	UART0_Senddata(520%256);

}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void show_ldshan_qiehuan(void){
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x15);
	UART0_Senddata(0x82);
	UART0_Senddata(0x01);
	UART0_Senddata(0x90);
	UART0_Senddata(0x00);
	UART0_Senddata(0x06);
    UART0_Senddata(0x00);
	UART0_Senddata(0x01);
	UART0_Senddata(0x00);
	UART0_Senddata(0x05);
	UART0_Senddata(649/256);
	UART0_Senddata(649%256);
    UART0_Senddata(519/256);
	UART0_Senddata(519%256);
	UART0_Senddata(792/256);
	UART0_Senddata(792%256);
	UART0_Senddata(577/256);
	UART0_Senddata(577%256);
	UART0_Senddata(649/256);
	UART0_Senddata(649%256);
    UART0_Senddata(519/256);
	UART0_Senddata(519%256);

}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void show_ldheng_qiehuan(void){
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x15);
	UART0_Senddata(0x82);
	UART0_Senddata(0x01);
	UART0_Senddata(0x90);
	UART0_Senddata(0x00);
	UART0_Senddata(0x06);
    UART0_Senddata(0x00);
	UART0_Senddata(0x01);
	UART0_Senddata(0x00);
	UART0_Senddata(0x02);
	UART0_Senddata(649/256);
	UART0_Senddata(649%256);
    UART0_Senddata(519/256);
	UART0_Senddata(519%256);
	UART0_Senddata(792/256);
	UART0_Senddata(792%256);
	UART0_Senddata(577/256);
	UART0_Senddata(577%256);
	UART0_Senddata(649/256);
	UART0_Senddata(649%256);
    UART0_Senddata(519/256);
	UART0_Senddata(519%256);

}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void show_double_qiehuan(void){
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x15);
	UART0_Senddata(0x82);
	UART0_Senddata(0x02);
	UART0_Senddata(0x20);
	UART0_Senddata(0x00);
	UART0_Senddata(0x06);
    UART0_Senddata(0x00);
	UART0_Senddata(0x01);
	UART0_Senddata(0x00);
	UART0_Senddata(0x05);
	UART0_Senddata(341/256);
	UART0_Senddata(341%256);
    UART0_Senddata(266/256);
	UART0_Senddata(266%256);
	UART0_Senddata(638/256);
	UART0_Senddata(638%256);
	UART0_Senddata(351/256);
	UART0_Senddata(351%256);
	UART0_Senddata(341/256);
	UART0_Senddata(341%256);
    UART0_Senddata(266/256);
	UART0_Senddata(266%256);

}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void show_single_qiehuan(void){
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x15);
	UART0_Senddata(0x82);
	UART0_Senddata(0x02);
	UART0_Senddata(0x20);
	UART0_Senddata(0x00);
	UART0_Senddata(0x06);
    UART0_Senddata(0x00);
	UART0_Senddata(0x01);
	UART0_Senddata(0x00);
	UART0_Senddata(0x02);
	UART0_Senddata(341/256);
	UART0_Senddata(341%256);
    UART0_Senddata(266/256);
	UART0_Senddata(266%256);
	UART0_Senddata(638/256);
	UART0_Senddata(638%256);
	UART0_Senddata(351/256);
	UART0_Senddata(351%256);
	UART0_Senddata(341/256);
	UART0_Senddata(341%256);
    UART0_Senddata(266/256);
	UART0_Senddata(266%256);

}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void show_long_qiehuan(void){
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x15);
	UART0_Senddata(0x82);
	UART0_Senddata(0x02);
	UART0_Senddata(0x10);
	UART0_Senddata(0x00);
	UART0_Senddata(0x06);
    UART0_Senddata(0x00);
	UART0_Senddata(0x01);
	UART0_Senddata(0x00);
	UART0_Senddata(0x05);
	UART0_Senddata(42/256);
	UART0_Senddata(42%256);
    UART0_Senddata(266/256);
	UART0_Senddata(266%256);
	UART0_Senddata(339/256);
	UART0_Senddata(339%256);
	UART0_Senddata(351/256);
	UART0_Senddata(351%256);
	UART0_Senddata(42/256);
	UART0_Senddata(42%256);
    UART0_Senddata(266/256);
	UART0_Senddata(266%256);

}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void show_short_qiehuan(void){
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x15);
	UART0_Senddata(0x82);
	UART0_Senddata(0x02);
	UART0_Senddata(0x10);
	UART0_Senddata(0x00);
	UART0_Senddata(0x06);
    UART0_Senddata(0x00);
	UART0_Senddata(0x01);
	UART0_Senddata(0x00);
	UART0_Senddata(0x02);
	UART0_Senddata(42/256);
	UART0_Senddata(42%256);
    UART0_Senddata(266/256);
	UART0_Senddata(266%256);
	UART0_Senddata(339/256);
	UART0_Senddata(339%256);
	UART0_Senddata(351/256);
	UART0_Senddata(351%256);
	UART0_Senddata(42/256);
	UART0_Senddata(42%256);
    UART0_Senddata(266/256);
	UART0_Senddata(266%256);

}
#endif




#if 0 /* Uncalled legacy UI: no C call sites. */
void Display_FeedBackEnergyVolt_left(uint cc,uint dd){
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(8);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0xa0);
	UART0_Send("A",1);
	UART0_Senddata(cc/100+0x30); 
	UART0_Send(".",1);
	UART0_Senddata(cc%100/10+0x30);
	UART0_Senddata(cc%10+0x30);
		Delay( 1000 );
	
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(8);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0xa5);
	UART0_Send("B",1);
	UART0_Senddata(dd/100+0x30); 
	UART0_Send(".",1);
	UART0_Senddata(dd%100/10+0x30);
	UART0_Senddata(dd%10+0x30);
	Delay( 1000 );
	
}
#endif





#if 0 /* Uncalled legacy UI: no C call sites. */
void Display_FeedBackEnergyVolt_right(uint cc,uint dd){
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(8);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0xb0);
	UART0_Send("A",1);
	UART0_Senddata(cc/100+0x30); 
	UART0_Send(".",1);
	UART0_Senddata(cc%100/10+0x30);
	UART0_Senddata(cc%10+0x30);
	Delay( 1000 );
	
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(8);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0xb5);
	UART0_Send("B",1);
	UART0_Senddata(dd/100+0x30); 
	UART0_Send(".",1);
	UART0_Senddata(dd%100/10+0x30);
	UART0_Senddata(dd%10+0x30);
	Delay( 1000 );
}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void LCD_A_ChargeVolt (uint cc)
{   
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(8);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0xaa);
	UART0_Send("A",1);
	UART0_Senddata(cc/100+0x30);
	UART0_Senddata(cc%100/10+0x30);
	UART0_Senddata(cc%10+0x30);
	UART0_Send("V",1);
}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void LCD_B_ChargeVolt (uint cc)
{   
   UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(8);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0xba);
	UART0_Send("B",1);
	UART0_Senddata(cc/100+0x30);
	UART0_Senddata(cc%100/10+0x30);
	UART0_Senddata(cc%10+0x30);
	UART0_Send("V",1);
}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void LCD_Curing(void)
{/*    治疗中----	 */
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);								
	UART0_Send("激光发射中....",14);

}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void LCD_Pulsetime ()
{
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);
	if(rbuf[8]==0x18)								
		UART0_Send("短脉宽        ",14);
	else if(rbuf[8]==0x19)								
		UART0_Send("长脉宽        ",14);
	else if(rbuf[8]==0x1A)								
		UART0_Send("单脉冲模式    ",14);
	else if(rbuf[8]==0x1B)								
		UART0_Send("多脉冲模式    ",14);

}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void LCD_jiaozhengtime ()
{
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);								
	UART0_Send("请校正系统时间",14);
}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void LCD_caijiaota_left ()
{/* 请踩下脚踏继续*/
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);								
	UART0_Send("请踩左踏板继续",14);
}
#endif

					 

#if 0 /* Uncalled legacy UI: no C call sites. */
void LCD_caijiaota_right ()
{/* 请踩下脚踏继续*/
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);								
	UART0_Send("请踩右踏板继续",14);
}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void LCD_clean_caijiaota ()
{/* 清除显示*/
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);								
	UART0_Send("              ",14);

}
#endif



void LCDzhiliaojizijian (  )
{	
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);								
	UART0_Send("治疗机自检中  ",14);

}
void SysFault(uchar i)
{    
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);
	UART0_Send("系统故障    ",12);
	UART0_Senddata(0x30+i/10);										
	UART0_Senddata(0x30+i%10);
 	
}



#if 0 /* Uncalled legacy UI: no C call sites. */
void LCD_WatertemOk(void)
{/*请按待机按钮恢复正常工作*/
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);								
	UART0_Send("请点",4);
	UART0_Senddata(0xB4);//待
	UART0_Senddata(0xFD);
	UART0_Send("机键继续",8);
	
}
#endif

void LCD_CloseDoor(void)
{/*     请关门!          */

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);								
	UART0_Send("请关门        ",14);  
}

void LCD_CheckFeetSwitch (void)
{/*      请关机    检查脚踏开关接线*/
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);								
	UART0_Send("请检查脚踏开关",14); 
}

void LCD_InsertFiber (void)
{/*    请插入光纤    */
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);								
	UART0_Send("请插入光纤    ",14); 
}
void LCD_WaterSteamError (void)
{
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);								
	UART0_Send("水流量低      ",14); 
}
void LCD_PowerError (void)
{

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);								
	UART0_Send("电源故障      ",14); 
}


#if 0 /* Uncalled legacy UI: no C call sites. */
void LCD_SystemAdjust (void)
{/*    系统调整*/

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);								
	UART0_Send("系统调整中    ",14); 		

}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void eeprom_eror (void)
{
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);								
	UART0_Send("存储器错误    ",14); 

		
}
#endif

void LCD_DianJi_TingZhuanorTaiMan (void)
{
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);								
	UART0_Send("电机停转或太慢",14); 

}

void LCD_SetParameterNewly (void)/*请重新设置参数*/
{
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);								
	UART0_Send("请重新设置参数",14); 

}


void LCD_WatertemDanger (void)
{/*水温超高请暂停使用等待水温恢复正常*/

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);
	UART0_Send("水温",4);	
	UART0_Senddata(0xB9);//过
	UART0_Senddata(0xFD);							
	UART0_Send("高请等",6); 
	UART0_Senddata(0xB4);//待
	UART0_Senddata(0xFD);
}

void LCD_WatertemisFalling ( void )
{
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);								
	UART0_Send("水温",4);	
	UART0_Senddata(0xB9);//过
	UART0_Senddata(0xFD);							
	UART0_Send("低      ",8); 
}


void fnShowwork_info_lishiqingchu(uchar cccc )
{	   
	uchar dizhi_h,dizhi_l;
	if(cccc==1){
	  dizhi_h=0x10;
	  dizhi_l=0x00;
	}else if(cccc==2){
	  dizhi_h=0x10;
	  dizhi_l=0x70;
	}else if(cccc==3){
	  dizhi_h=0x11;
	  dizhi_l=0x00;
	}else if(cccc==4){
	  dizhi_h=0x11;
	  dizhi_l=0x70;
	}else if(cccc==5){
	  dizhi_h=0x12;
	  dizhi_l=0x00;
	}else if(cccc==6){
	  dizhi_h=0x12;
	  dizhi_l=0x70;
	}else if(cccc==7){
	  dizhi_h=0x13;
	  dizhi_l=0x00;
	}else if(cccc==8){
	  dizhi_h=0x13;
	  dizhi_l=0x70;
	}else if(cccc==9){
	  dizhi_h=0x14;
	  dizhi_l=0x00;
	}else if(cccc==10){
	  dizhi_h=0x14;
	  dizhi_l=0x70;
	}
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(45);	 //数据+指令每次不得大于256
	UART0_Senddata(0x82);
	UART0_Senddata(dizhi_h);
	UART0_Senddata(dizhi_l);	
	UART0_Send("                                          ",42);
	Delay( 1000 );
	Delay( 1000 );

}

void fnShowwork_info_lishi(uchar cccc )
{	   
	uchar dizhi_h,dizhi_l;
	ulong maichong,nengliang,shijian;
	maichong=work_info_read[6]*65536+work_info_read[7]*256+work_info_read[8];
	nengliang=work_info_read[9]*65536+work_info_read[10]*256+work_info_read[11];
	shijian=work_info_read[12]*256+work_info_read[13];
	if(cccc==1){
	  dizhi_h=0x10;
	  dizhi_l=0x00;
	}else if(cccc==2){
	  dizhi_h=0x10;
	  dizhi_l=0x70;
	}else if(cccc==3){
	  dizhi_h=0x11;
	  dizhi_l=0x00;
	}else if(cccc==4){
	  dizhi_h=0x11;
	  dizhi_l=0x70;
	}else if(cccc==5){
	  dizhi_h=0x12;
	  dizhi_l=0x00;
	}else if(cccc==6){
	  dizhi_h=0x12;
	  dizhi_l=0x70;
	}else if(cccc==7){
	  dizhi_h=0x13;
	  dizhi_l=0x00;
	}else if(cccc==8){
	  dizhi_h=0x13;
	  dizhi_l=0x70;
	}else if(cccc==9){
	  dizhi_h=0x14;
	  dizhi_l=0x00;
	}else if(cccc==10){
	  dizhi_h=0x14;
	  dizhi_l=0x70;
	}
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(43);	 //数据+指令每次不得大于256
	UART0_Senddata(0x82);
	UART0_Senddata(dizhi_h);
	UART0_Senddata(dizhi_l);	
	UART0_Senddata((work_info_read[0]/16)|0x30);
	UART0_Senddata((work_info_read[0]%16)|0x30);
	UART0_Send("/",1);
	UART0_Senddata((work_info_read[1]/16)|0x30);
	UART0_Senddata((work_info_read[1]%16)|0x30);
	UART0_Send("/",1);
	UART0_Senddata((work_info_read[2]/16)|0x30);
	UART0_Senddata((work_info_read[2]%16)|0x30);
	UART0_Send(" ",1);
	UART0_Senddata((work_info_read[3]/16)|0x30);
	UART0_Senddata((work_info_read[3]%16)|0x30);
	UART0_Send(":",1);
	UART0_Senddata((work_info_read[4]/16)|0x30);
	UART0_Senddata((work_info_read[4]%16)|0x30);
	UART0_Send(":",1);
	UART0_Senddata((work_info_read[5]/16)|0x30);
	UART0_Senddata((work_info_read[5]%16)|0x30);
	UART0_Send(" ",1);
	
	UART0_Senddata((maichong/1000000)|0x30);	  //共7位显示
	UART0_Senddata((maichong/100000%10)|0x30);
	UART0_Senddata((maichong/10000%10)|0x30);
	UART0_Senddata((maichong/1000%10)|0x30);
	UART0_Senddata((maichong/100%10)|0x30);
	UART0_Senddata((maichong/10%10)|0x30);
	UART0_Senddata((maichong%10)|0x30);
	UART0_Send(" ",1);
	
	UART0_Senddata((nengliang/1000000)|0x30);	  //共7位显示
	UART0_Senddata((nengliang/100000%10)|0x30);
	UART0_Senddata((nengliang/10000%10)|0x30);
	UART0_Senddata((nengliang/1000%10)|0x30);
	UART0_Senddata((nengliang/100%10)|0x30);
	UART0_Senddata((nengliang/10%10)|0x30);
	UART0_Senddata((nengliang%10)|0x30);
	UART0_Send("  ",2);
	
	UART0_Senddata((shijian/1000)|0x30);	  //共4位显示
	UART0_Senddata((shijian/100%10)|0x30);
	UART0_Senddata((shijian/10%10)|0x30);
	UART0_Send(".",1);
	UART0_Senddata((shijian%10)|0x30);
	Delay( 1000 );
	Delay( 1000 );
}



#if 0 /* Uncalled legacy UI: no C call sites. */
void fnShowwork_RH_HJ(void )
{
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(16);	 //数据+指令每次不得大于256
	UART0_Senddata(0x82);
	UART0_Senddata(0x17);
	UART0_Senddata(0x00);	
	UART0_Senddata((temperature_HJ/100)|0x30);	  
	UART0_Senddata((temperature_HJ/10%10)|0x30);
	UART0_Send(".",1);
	UART0_Senddata((temperature_HJ%10)|0x30);
	UART0_Send("℃  ",3);
	UART0_Senddata((humidity_HJ/100)|0x30);	  
	UART0_Senddata((humidity_HJ/10%10)|0x30);
	UART0_Send(".",1);
	UART0_Senddata((humidity_HJ%10)|0x30);
	UART0_Send("RH",2);
	Delay( 1000 );

}
#endif



void fnShowwork_info_benci(void )
{
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(10);	 //数据+指令每次不得大于256
	UART0_Senddata(0x82);
	UART0_Senddata(0x16);
	UART0_Senddata(0x00);
	UART0_Senddata((TotalPulse_benci/1000000)|0x30);	  //共7位显示
	UART0_Senddata((TotalPulse_benci/100000%10)|0x30);
	UART0_Senddata((TotalPulse_benci/10000%10)|0x30);
	UART0_Senddata((TotalPulse_benci/1000%10)|0x30);
	UART0_Senddata((TotalPulse_benci/100%10)|0x30);
	UART0_Senddata((TotalPulse_benci/10%10)|0x30);
	UART0_Senddata((TotalPulse_benci%10)|0x30);
	Delay( 1000 );

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(10);	 //数据+指令每次不得大于256
	UART0_Senddata(0x82);
	UART0_Senddata(0x16);
	UART0_Senddata(0x10);
	UART0_Senddata((TotalJoule_benci_1/1000000)|0x30);	  //共7位显示
	UART0_Senddata((TotalJoule_benci_1/100000%10)|0x30);
	UART0_Senddata((TotalJoule_benci_1/10000%10)|0x30);
	UART0_Senddata((TotalJoule_benci_1/1000%10)|0x30);
	UART0_Senddata((TotalJoule_benci_1/100%10)|0x30);
	UART0_Senddata((TotalJoule_benci_1/10%10)|0x30);
	UART0_Senddata((TotalJoule_benci_1%10)|0x30);
	Delay( 1000 );

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(8);	 //数据+指令每次不得大于256
	UART0_Senddata(0x82);
	UART0_Senddata(0x16);
	UART0_Senddata(0x20);
	UART0_Senddata(((uint)Totalminutes_benci/1000)|0x30);	  //共4位显示
	UART0_Senddata(((uint)Totalminutes_benci/100%10)|0x30);
	UART0_Senddata(((uint)Totalminutes_benci/10%10)|0x30);
	UART0_Send(".",1);
	UART0_Senddata(((uint)Totalminutes_benci%10)|0x30);
	Delay( 1000 );

}


void fnShowwork_database(void )
{
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(12);	 //数据+指令每次不得大于256
	UART0_Senddata(0x82);
	UART0_Senddata(0x16);
	UART0_Senddata(0x30);	
	UART0_Senddata((tuijian_database[0][0]/10)|0x30);
	UART0_Senddata((tuijian_database[0][0]%10)|0x30);
	UART0_Send("Hz ",3);
	UART0_Senddata((tuijian_database[0][1]/10)|0x30);
	UART0_Send(".",1);
	UART0_Senddata((tuijian_database[0][1]%10)|0x30);
	UART0_Send("J",1);
	Delay( 1000 );

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(12);	 //数据+指令每次不得大于256
	UART0_Senddata(0x82);
	UART0_Senddata(0x16);
	UART0_Senddata(0x40);	
	UART0_Senddata((tuijian_database[0][0]/10)|0x30);
	UART0_Senddata((tuijian_database[0][0]%10)|0x30);
	UART0_Send("Hz ",3);
	UART0_Senddata((tuijian_database[0][2]/10)|0x30);
	UART0_Send(".",1);
	UART0_Senddata((tuijian_database[0][2]%10)|0x30);
	UART0_Send("J",1);
	Delay( 1000 );

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(12);	 //数据+指令每次不得大于256
	UART0_Senddata(0x82);
	UART0_Senddata(0x16);
	UART0_Senddata(0x50);	
	UART0_Senddata((tuijian_database[1][0]/10)|0x30);
	UART0_Senddata((tuijian_database[1][0]%10)|0x30);
	UART0_Send("Hz ",3);
	UART0_Senddata((tuijian_database[1][1]/10)|0x30);
	UART0_Send(".",1);
	UART0_Senddata((tuijian_database[1][1]%10)|0x30);
	UART0_Send("J",1);
	Delay( 1000 );

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(12);	 //数据+指令每次不得大于256
	UART0_Senddata(0x82);
	UART0_Senddata(0x16);
	UART0_Senddata(0x60);	
	UART0_Senddata((tuijian_database[1][0]/10)|0x30);
	UART0_Senddata((tuijian_database[1][0]%10)|0x30);
	UART0_Send("Hz ",3);
	UART0_Senddata((tuijian_database[1][2]/10)|0x30);
	UART0_Send(".",1);
	UART0_Senddata((tuijian_database[1][2]%10)|0x30);
	UART0_Send("J",1);
	Delay( 1000 );

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(12);	 //数据+指令每次不得大于256
	UART0_Senddata(0x82);
	UART0_Senddata(0x16);
	UART0_Senddata(0x70);	
	UART0_Senddata((tuijian_database[2][0]/10)|0x30);
	UART0_Senddata((tuijian_database[2][0]%10)|0x30);
	UART0_Send("Hz ",3);
	UART0_Senddata((tuijian_database[2][1]/10)|0x30);
	UART0_Send(".",1);
	UART0_Senddata((tuijian_database[2][1]%10)|0x30);
	UART0_Send("J",1);
	Delay( 1000 );

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(12);	 //数据+指令每次不得大于256
	UART0_Senddata(0x82);
	UART0_Senddata(0x16);
	UART0_Senddata(0x80);	
	UART0_Senddata((tuijian_database[2][0]/10)|0x30);
	UART0_Senddata((tuijian_database[2][0]%10)|0x30);
	UART0_Send("Hz ",3);
	UART0_Senddata((tuijian_database[2][2]/10)|0x30);
	UART0_Send(".",1);
	UART0_Senddata((tuijian_database[2][2]%10)|0x30);
	UART0_Send("J",1);
	Delay( 1000 );

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(12);	 //数据+指令每次不得大于256
	UART0_Senddata(0x82);
	UART0_Senddata(0x16);
	UART0_Senddata(0x90);	
	UART0_Senddata((tuijian_database[3][0]/10)|0x30);
	UART0_Senddata((tuijian_database[3][0]%10)|0x30);
	UART0_Send("Hz ",3);
	UART0_Senddata((tuijian_database[3][1]/10)|0x30);
	UART0_Send(".",1);
	UART0_Senddata((tuijian_database[3][1]%10)|0x30);
	UART0_Send("J",1);
	Delay( 1000 );

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(12);	 //数据+指令每次不得大于256
	UART0_Senddata(0x82);
	UART0_Senddata(0x16);
	UART0_Senddata(0xA0);	
	UART0_Senddata((tuijian_database[3][0]/10)|0x30);
	UART0_Senddata((tuijian_database[3][0]%10)|0x30);
	UART0_Send("Hz ",3);
	UART0_Senddata((tuijian_database[3][2]/10)|0x30);
	UART0_Send(".",1);
	UART0_Senddata((tuijian_database[3][2]%10)|0x30);
	UART0_Send("J",1);
	Delay( 1000 );

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(12);	 //数据+指令每次不得大于256
	UART0_Senddata(0x82);
	UART0_Senddata(0x16);
	UART0_Senddata(0xB0);	
	UART0_Senddata((tuijian_database[4][0]/10)|0x30);
	UART0_Senddata((tuijian_database[4][0]%10)|0x30);
	UART0_Send("Hz ",3);
	UART0_Senddata((tuijian_database[4][1]/10)|0x30);
	UART0_Send(".",1);
	UART0_Senddata((tuijian_database[4][1]%10)|0x30);
	UART0_Send("J",1);
	Delay( 1000 );

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(12);	 //数据+指令每次不得大于256
	UART0_Senddata(0x82);
	UART0_Senddata(0x16);
	UART0_Senddata(0xC0);	
	UART0_Senddata((tuijian_database[4][0]/10)|0x30);
	UART0_Senddata((tuijian_database[4][0]%10)|0x30);
	UART0_Send("Hz ",3);
	UART0_Senddata((tuijian_database[4][2]/10)|0x30);
	UART0_Send(".",1);
	UART0_Senddata((tuijian_database[4][2]%10)|0x30);
	UART0_Send("J",1);
	Delay( 1000 );

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(12);	 //数据+指令每次不得大于256
	UART0_Senddata(0x82);
	UART0_Senddata(0x16);
	UART0_Senddata(0xD0);	
	UART0_Senddata((tuijian_database[5][0]/10)|0x30);
	UART0_Senddata((tuijian_database[5][0]%10)|0x30);
	UART0_Send("Hz ",3);
	UART0_Senddata((tuijian_database[5][1]/10)|0x30);
	UART0_Send(".",1);
	UART0_Senddata((tuijian_database[5][1]%10)|0x30);
	UART0_Send("J",1);
	Delay( 1000 );

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(12);	 //数据+指令每次不得大于256
	UART0_Senddata(0x82);
	UART0_Senddata(0x16);
	UART0_Senddata(0xE0);	
	UART0_Senddata((tuijian_database[5][0]/10)|0x30);
	UART0_Senddata((tuijian_database[5][0]%10)|0x30);
	UART0_Send("Hz ",3);
	UART0_Senddata((tuijian_database[5][2]/10)|0x30);
	UART0_Send(".",1);
	UART0_Senddata((tuijian_database[5][2]%10)|0x30);
	UART0_Send("J",1);
	Delay( 1000 );

}



#if 0 /* Uncalled legacy UI: no C call sites. */
void fnshowshuiliu_JiaoZhun(void){
    
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(17);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0c);
	UART0_Senddata(0x50);
	UART0_Send("水流量低      ",14);

}
#endif


void MF_1RFerro(void){

    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(17);
	UART0_Senddata(0x82);
	UART0_Senddata(0x08);
	UART0_Senddata(0xD0);
	UART0_Send("  RF通信异常  ",14);
}


#if 0 /* Uncalled legacy UI: no C call sites. */
void show_fashe_left(void){
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x15);
	UART0_Senddata(0x82);
	UART0_Senddata(0x02);
	UART0_Senddata(0x00);
	UART0_Senddata(0x00);
	UART0_Senddata(0x06);
    UART0_Senddata(0x00);
	UART0_Senddata(0x01);
	UART0_Senddata(0x00);
	UART0_Senddata(0x05);
	UART0_Senddata(223/256);
	UART0_Senddata(223%256);
    UART0_Senddata(34/256);
	UART0_Senddata(34%256);
	UART0_Senddata(312/256);
	UART0_Senddata(312%256);
	UART0_Senddata(60/256);
	UART0_Senddata(60%256);
	UART0_Senddata(223/256);
	UART0_Senddata(223%256);
    UART0_Senddata(34/256);
	UART0_Senddata(34%256);

}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void show_fashe_right(void){
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x15);
	UART0_Senddata(0x82);
	UART0_Senddata(0x02);
	UART0_Senddata(0x50);
	UART0_Senddata(0x00);
	UART0_Senddata(0x06);
    UART0_Senddata(0x00);
	UART0_Senddata(0x01);
	UART0_Senddata(0x00);
	UART0_Senddata(0x05);
	UART0_Senddata(541/256);
	UART0_Senddata(541%256);
    UART0_Senddata(34/256);
	UART0_Senddata(34%256);
	UART0_Senddata(627/256);
	UART0_Senddata(627%256);
	UART0_Senddata(60/256);
	UART0_Senddata(60%256);
	UART0_Senddata(541/256);
	UART0_Senddata(541%256);
    UART0_Senddata(34/256);
	UART0_Senddata(34%256);

}
#endif



#if 0 /* Uncalled legacy UI: no C call sites. */
void show_fashe_no(void){
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x15);
	UART0_Senddata(0x82);
	UART0_Senddata(0x02);
	UART0_Senddata(0x00);
	UART0_Senddata(0x00);
	UART0_Senddata(0x06);
    UART0_Senddata(0x00);
	UART0_Senddata(0x01);
	UART0_Senddata(0x00);
	UART0_Senddata(0x02);
	UART0_Senddata(223/256);
	UART0_Senddata(223%256);
    UART0_Senddata(34/256);
	UART0_Senddata(34%256);
	UART0_Senddata(312/256);
	UART0_Senddata(312%256);
	UART0_Senddata(60/256);
	UART0_Senddata(60%256);
	UART0_Senddata(223/256);
	UART0_Senddata(223%256);
    UART0_Senddata(34/256);
	UART0_Senddata(34%256);
	Delay (100);
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(0x15);
	UART0_Senddata(0x82);
	UART0_Senddata(0x02);
	UART0_Senddata(0x50);
	UART0_Senddata(0x00);
	UART0_Senddata(0x06);
    UART0_Senddata(0x00);
	UART0_Senddata(0x01);
	UART0_Senddata(0x00);
	UART0_Senddata(0x02);
	UART0_Senddata(541/256);
	UART0_Senddata(541%256);
    UART0_Senddata(34/256);
	UART0_Senddata(34%256);
	UART0_Senddata(627/256);
	UART0_Senddata(627%256);
	UART0_Senddata(60/256);
	UART0_Senddata(60%256);
	UART0_Senddata(541/256);
	UART0_Senddata(541%256);
    UART0_Senddata(34/256);
	UART0_Senddata(34%256);

}
#endif



void RF_init_qingchu(void){
	
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
  UART0_Senddata(29);
	UART0_Senddata(0x82);
	UART0_Senddata(0x18);
	UART0_Senddata(0x00);
	UART0_Send("                          ",26);
	Delay( 1000 );
  
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
  UART0_Senddata(5);
	UART0_Senddata(0x82);
	UART0_Senddata(0x19);
	UART0_Senddata(0x00);
	UART0_Send("  ",2);
	Delay( 1000 );
	
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
  UART0_Senddata(19);
	UART0_Senddata(0x82);
	UART0_Senddata(0x19);
	UART0_Senddata(0x50);
	UART0_Send("                ",16);
	Delay( 1000 );
}

void RF_initshow(void){

	uchar chaoxiancishu;
	
	chaoxiancishu=data_rf[10];
	if(chaoxiancishu>=10){
		chaoxiancishu=0;
	}else{
		chaoxiancishu =10-chaoxiancishu;
	}	
	
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(29);
	UART0_Senddata(0x82);
	UART0_Senddata(0x18);
	UART0_Senddata(0x00);
	if(data_rf[0]==0x01&&data_rf[1]==0x01){
		UART0_Send("爱科凯能  AT-HF-1000um    ",26);
		gx_ener_restrict=1;
	}
	else if(data_rf[0]==0x01&&data_rf[1]==0x02){
		UART0_Send("爱科凯能  AT-HF- 600um    ",26);
		gx_ener_restrict=2;
	}
	else if(data_rf[0]==0x01&&data_rf[1]==0x03){
		UART0_Send("爱科凯能  AT-HF- 400um    ",26);
		gx_ener_restrict=3;
	}	
	else if(data_rf[0]==0x01&&data_rf[1]==0x04){
		UART0_Send("爱科凯能  AT-HF- 200um    ",26);
		gx_ener_restrict=4;
	}
	else{
		UART0_Send("爱科凯能  光纤规格：未知  ",26);
		gx_ener_restrict=1;
	}
	Delay( 1000 );

// 	UART0_Senddata(0x5a);
// 	UART0_Senddata(0xa5);
//     UART0_Senddata(5);
// 	UART0_Senddata(0x82);
// 	UART0_Senddata(0x19);
// 	UART0_Senddata(0x00);
// 	UART0_Senddata(chaoxiancishu/10+0x30);
// 	UART0_Senddata(chaoxiancishu%10+0x30);
// 	Delay( 1000 );
}

void RF_gxlianjieshow(void){

    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(29);
	UART0_Senddata(0x82);
	UART0_Senddata(0x18);
	UART0_Senddata(0x00);
	UART0_Send("请连接光纤                ",26);
	Delay( 1000 );
}

void RF_gxshow(void){

    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(29);
	UART0_Senddata(0x82);
	UART0_Senddata(0x18);
	UART0_Senddata(0x00);
	UART0_Send("请使用爱科凯能光纤        ",26);
	Delay( 1000 );
}

void RF_erroshow(void){

    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(29);
	UART0_Senddata(0x82);
	UART0_Senddata(0x18);
	UART0_Senddata(0x00);
	UART0_Send("系统故障80                ",26);
	Delay( 1000 );
}



void GX_shixiaoshow(void){

	uchar chaoxiancishu;
	chaoxiancishu=data_rf[10];
	chaoxiancishu -=10;
	
    UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(19);
	UART0_Senddata(0x82);
	UART0_Senddata(0x19);
	UART0_Senddata(0x50);
	UART0_Send("请及时更换光纤！",16);
	Delay( 1000 );
}


#if 0 /* Uncalled legacy UI: no C call sites. */
void GX_cishushanshuo(void){

  UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
  UART0_Senddata(19);
	UART0_Senddata(0x82);
	UART0_Senddata(0x19);
	UART0_Senddata(0x50);
	UART0_Send("光纤寿命剩余",12);
	UART0_Senddata(data_rf[11]/10+0x30);
	UART0_Senddata(data_rf[11]%10+0x30);
	UART0_Send("次",2);
	Delay (50000);
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
  UART0_Senddata(19);
	UART0_Senddata(0x82);
	UART0_Senddata(0x19);
	UART0_Senddata(0x50);
	UART0_Send("                ",16);
	Delay (50000);
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
  UART0_Senddata(19);
	UART0_Senddata(0x82);
	UART0_Senddata(0x19);
	UART0_Senddata(0x50);
	UART0_Send("光纤寿命剩余",12);
	UART0_Senddata(data_rf[11]/10+0x30);
	UART0_Senddata(data_rf[11]%10+0x30);
	UART0_Send("次",2);
	Delay (50000);
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
  UART0_Senddata(19);
	UART0_Senddata(0x82);
	UART0_Senddata(0x19);
	UART0_Senddata(0x50);
	UART0_Send("                ",16);
	Delay (50000);
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
  UART0_Senddata(19);
	UART0_Senddata(0x82);
	UART0_Senddata(0x19);
	UART0_Senddata(0x50);
	UART0_Send("光纤寿命剩余",12);
	UART0_Senddata(data_rf[11]/10+0x30);
	UART0_Senddata(data_rf[11]%10+0x30);
	UART0_Send("次",2);
	Delay (1000);
}
#endif


void BY_tishi (void)
{
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
  UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);								
	UART0_Send("请及时保养设备",14); 
	Delay_1s();
	Alarm(sound3);
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
  UART0_Senddata(0x11);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x80);		
	UART0_Send("请按",4); 
	UART0_Senddata(0xB4);//待
	UART0_Senddata(0xFD);	
	UART0_Send("机键继续",8); 
	Delay_1s();
}

void baoyang_dangqianjishu (  )
{	

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(5);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x40);
	UART0_Senddata(baoyang_jishu/256);
	UART0_Senddata(baoyang_jishu%256);
	Delay( 1000 );

}

void baoyang_cankaoshu (  )
{	

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(5);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x50);
	UART0_Senddata(baoyang_cankao/256);
	UART0_Senddata(baoyang_cankao%256);
	Delay( 1000 );

}

void baoyang_gxshu (  )
{	

	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
    UART0_Senddata(5);
	UART0_Senddata(0x82);
	UART0_Senddata(0x0D);
	UART0_Senddata(0x60);
	UART0_Senddata(0);
	UART0_Senddata(guangxian_shouming);
	Delay( 1000 );

}


#if 0 /* Uncalled legacy UI: no C call sites. */
void LCD_zengliangtiaojie_xiuzheng (uchar cccc)
{
	UART0_Senddata(0x5a);
	UART0_Senddata(0xa5);
  UART0_Senddata(0x05);
	UART0_Senddata(0x82);
	UART0_Senddata(0x00);
	UART0_Senddata(0x51);			
	UART0_Senddata(0);			
	UART0_Senddata(cccc);									
																																																					
}
#endif





















