#include "include\includes.h"
#include "include\main2.h"

/*
信号与状态

状态信号	成功（单片机输入端）	失败（单片机输入端）	
SLQSL	1	0	
SJT2	0	1	踩下与未踩
SJT1	1	0	
SLS	1	0	
SYM	1	0	
SGX	1	0	
SDY-A	0	1	
SDY-B	0	1	
SYR-A	1	0	
SYR-B	1	0	
SWGZ	1	0	打开与关闭
SWGZ0	0	1	
SZGZ-A	1	0	
SZGZ0-A	0	1	
SZGZ-B	1	0	
SZGZ0-B	0	1	
控制信号			
CYR-A	0	1	预燃与撤销
CYR-B	0	1	
CWGZ	0	1	打开与关闭
CZGZ-A	0	1	
CZGZ-B	0	1	
STY	1	0	正常与警报
STG	1	0	
PULSE	1→0→1	1	触发与不
CCDFD	0	1	未踩下与踩下
PLAYE	1→0→1	1	触发与不
CA、CB	定位A时CA=0 CB=1	定位B时CA=1 CB=0	
ISD-A4~6	语音地址选择位
指示光恒亮
ONF=0	指示光闪
ONF=1  FLS=1	指示光灭
ONF=1  FLS=0	

*/

uchar DaiJi (void);
uchar ZhunBei (void);
uchar Database (void);
uchar Information (void);

void main(void){
	
	Status = 1;                      // 系统初始时为待机状态
	Initialize();										 // 初始化硬件外设

	/* Normal pulse widths come from the saved mode profiles. */
  long_short_pluse_flag = 0;
	
	TotalJoule_benci = 0;
	TotalJoule_benci_1  = 0;
  TotalPulse_benci = 0;
	Totalminutes_benci = 0;


		while (1)
		{
			
		    switch(Status){
		    	case 1: 
		    		Status = DaiJi();		  
		    	  break;
		    	case 2: 
		    		Status = ZhunBei();
		    	  break;
			  case 3: 
		    		Status = Database();
		    	  break;
			  case 4: 
		    		Status = Information();
		    	  break;
		    	default:
			      Status = 1;
		        break;
		    }
				
		}
}


uchar Database (void)
{ 
    uchar pinlv_temp,nengliang_left_temp,nengliang_right_temp;
    change_picture(0x04); 
    fnShowwork_database( );
    pinlv_temp=tuijian_database[0][0]; 
	nengliang_left_temp=tuijian_database[0][1];
	nengliang_right_temp=tuijian_database[0][2];
	show_database_qiehuan (0);
  while (1)
  { 
   if (rinterrupt==rinterrupt_Yes)
		{  
			rinterrupt = rinterrupt_No;
		 switch ( rbuf[8] )
		 {
			   
				case 0x30:
				{				
					change_picture(UI_MAIN);
					return 1;
				}
				break;
				case 0x31:
				{				
				  FlagPara = parachang; 
					SetFrequency=pinlv_temp;
				   SetEnergy_left=nengliang_left_temp;
				   SetEnergy_right=0;
				   change_picture(UI_MAIN);
				   return 1;
				}
				break;
				case 0x32:
				{				
				   pinlv_temp=tuijian_database[rbuf[8]-50][0]; 
				   nengliang_left_temp=tuijian_database[rbuf[8]-50][1];
				   nengliang_right_temp=tuijian_database[rbuf[8]-50][2];
				   show_database_qiehuan (rbuf[8]-50);
				}
				break;
				case 0x33:
				{				
				   pinlv_temp=tuijian_database[rbuf[8]-50][0]; 
				   nengliang_left_temp=tuijian_database[rbuf[8]-50][1];
				   nengliang_right_temp=tuijian_database[rbuf[8]-50][2];
				   show_database_qiehuan (rbuf[8]-50);
				}
				break;
				case 0x34:
				{				
				  pinlv_temp=tuijian_database[rbuf[8]-50][0]; 
				   nengliang_left_temp=tuijian_database[rbuf[8]-50][1];
				   nengliang_right_temp=tuijian_database[rbuf[8]-50][2];
				   show_database_qiehuan (rbuf[8]-50); 
				}
				break;
				case 0x35:
				{				
				  pinlv_temp=tuijian_database[rbuf[8]-50][0]; 
				   nengliang_left_temp=tuijian_database[rbuf[8]-50][1];
				   nengliang_right_temp=tuijian_database[rbuf[8]-50][2];
				   show_database_qiehuan (rbuf[8]-50);
				}
				break;
				case 0x36:
				{				
				  pinlv_temp=tuijian_database[rbuf[8]-50][0]; 
				   nengliang_left_temp=tuijian_database[rbuf[8]-50][1];
				   nengliang_right_temp=tuijian_database[rbuf[8]-50][2];
				   show_database_qiehuan (rbuf[8]-50); 
				}
				break;
				case 0x37:
				{				
				  pinlv_temp=tuijian_database[rbuf[8]-50][0]; 
				   nengliang_left_temp=tuijian_database[rbuf[8]-50][1];
				   nengliang_right_temp=tuijian_database[rbuf[8]-50][2];
				   show_database_qiehuan (rbuf[8]-50);
				}
				break;
		 }
	}
  }
}


uchar Information(void)
{
    NormalFlowHoldStop();
    if (ProductMetrics(UI_MAIN) == UI_PWD)
    {
        NormalFlowStop();
        normal_flow_active = 0;
        ADC0_Init();
        ProductPasswordPage();
        test1_6function();
        NormalFlowStop();
        normal_flow_active = 1;
        ProductSelectMode(product_mode);
        change_picture(UI_MAIN);
    }
    return 1;
}




/*0--进入待机、1--返回设参*/
uchar DaiJi(void)
{
    return NormalFlowStandby();
}



uchar ZhunBei(void)
{
    return NormalFlowReady();
}


/*timecount++;//50us加一，tf0溢出20次为1ms；counter单位是ms，电机周期的4分之一时间;count1ms实际上是50us加1，从放电瞬间开始加*/
#if 0
void T0_int (void) interrupt 1
{
   	TR0=0;
   	TL0 = (65536-92)%256;     //系统时钟12分频 作为定时器2时钟源	           
	  TH0 = (65536-92)/256;     //精度可以满足   此定时为50us，准确数为49.945us	  精度1%
   	TR0=1;
	
		count50us++;
	  if( double_pluse_flag )  //双脉冲模式
	  {
			if(Pulse_time_flag==1&&count50us==Pulse_time) {	  //第一个脉冲的放电延时的放电后沿
				PULSE = 0;					  //放电停止
				ucDischangingDianJi_T2overflows = 0x00;
												
			}
			if(Pulse_time_flag==1&&count50us==Pulse_jiange) {	  //第二个脉冲的放电延时的放电前沿
				CNL=0; 
				PULSE = 1;					  //放电开始										  
			} 
			if(Pulse_time_flag==1&&count50us==(Pulse_time2+Pulse_jiange)) {	  //第二个脉冲的放电延时的放电后沿
				PULSE = 0;					  //放电停止
				Pulse_time_flag=0;			  //清除放电标志
				TotalPulse_U++;/*12us*/
					CurPulse++;/*6us*/
				ucDischangingDianJi_T2overflows = 0x00;
												
			} 
		}else{   //单脉冲模式
			if(Pulse_time_flag==1&&count50us==Pulse_time) {	  //第一个脉冲的放电延时的放电后沿
				PULSE = 0;					  //放电停止
			  Pulse_time_flag=0;			  //清除放电标志
				TotalPulse_U++;/*12us*/
					CurPulse++;/*6us*/
				ucDischangingDianJi_T2overflows = 0x00;
												
			}
		}

}
#endif

void T0_int (void) interrupt 1
{
    if (open_loop_scheduler_active)
    {
        OpenLoopTimer0Edge();
        return;
    }

	TR0 = 0;
	TL0 = (65536-92)%256;
	TH0 = (65536-92)/256;
	TF0 = 0;
	count50us++;

	if (!Pulse_time_flag)
	{
		ET0 = 0;
		return;
	}

	if (!double_pluse_flag)
	{
		if (count50us >= Pulse_time)
		{
			PULSE = 0;
			Pulse_time_flag = 0;
			TotalPulse_U++;
			CurPulse++;
			ucDischangingDianJi_T2overflows = 0;
			ET0 = 0;
			return;
		}
	}
	else
	{
		if (count50us >= Pulse_time && count50us < Pulse_jiange)
			PULSE = 0;
		if (count50us >= Pulse_jiange && count50us < (uint)(Pulse_jiange + Pulse_time2))
		{
			CNL = 0;
			PULSE = 1;
		}
		if (count50us >= (uint)(Pulse_jiange + Pulse_time2))
		{
			PULSE = 0;
			Pulse_time_flag = 0;
			TotalPulse_U++;
			CurPulse++;
			ucDischangingDianJi_T2overflows = 0;
			ET0 = 0;
			return;
		}
	}
	TR0 = 1;
}

/*TF2溢出时间为0.03555556s，T2走一步时间为0.542us，5hz-20hz电机周期为200--50ms*/
void T2_int (void) interrupt 5
{
    if (open_loop_scheduler_active)
    {
        OpenLoopTimer2Tick();
        return;
    }


	if ( biChoiceT2Fun==T2Fun1 )
	{
		if (capture==T2MeasureSpeed)
		{
			if ( TF2==1 )/*Timer2  OverFlow65536*12/22118400=0.035555s*/
			{
				nb_overflows++;/*溢出计数增1，
				*/
			}
			if ( EXF2==1 )/*P1.1  产生负跳变*/
			{
				 ucSamples++;/*采样计数增1*/
				 nb_overflows_old +=nb_overflows;/*保存溢出计数*/
				 nb_overflows=0x0000;/*清除溢出计数*/
				 
				 if(ucSamples==1){
				 	nb_overflows_old=0;			 
				 	RCAP2_old = RCAP2H;
				 	RCAP2_old=(RCAP2_old<<8)&0xFF00;
				 	RCAP2_old |= RCAP2L;
				 }else if(ucSamples==7){
				 	EXEN2=0;				 	
				 }
			}
			EXF2=0;/*清除Timer2  外部事件标志*/
			TF2 = 0;/*清除Timer2  溢出标志*/
		}
		else if(capture==T2SpringDischarge_DingWei)
		{
			if ( EXF2==1)/*P1.1  产生负跳变*/
			{
				CNL=0;			       	  //能量反馈打开有效
				count50us=0;			  //放电计时清零
				onecheck_flag=1;		  //反馈只采集一次标志
				Pulse_time_flag=1;		  //放电标志
				TL0 = (65536-92)%256;     //系统时钟12分频 作为定时器0时钟源	           
				TH0 = (65536-92)/256;     //精度可以满足   此定时为50us，准确数为49.945us	  精度1%
// 				if(Select_Laser==ALight){								       
// 					adstart(1);  //a路电压检测   
// 			    }else if(Select_Laser == BLight){
// 					adstart(2);  //b路电压检测 
// 				}
//			Delay(200);				//5ms延时
				PULSE=1;	  //放电前沿
				ET0 = 1;
		    TR0 = 1;/*启动放电延时*/

				TR2 = 0;  //关闭定时器2，防止干扰再次触发放电
				ET2 = 0;										
				EXEN2=0;			//禁止引脚捕获功能	
				Clamp_flag=1;

				
			}
			if ( TF2==1 )/*Timer2  OverFlow*/
			{
				ucDischangingDianJi_T2overflows++;
			}
			EXF2 = 0;
			TF2 = 0;
		}
	}
	else                    //电机故障检测
	{
		if ( TF2==1 )/*Timer2  OverFlow:0.0355555s*/
		{
			uiT2OverFlows++;
		}
		if ( EXF2==1 )/*P1.1  产生负跳变*/
		{
			uiT2OverFlows = 0x00;
		}
		EXF2=0;/*清除Timer2  外部事件标志*/
		TF2 = 0;/*清除Timer2  溢出标志*/
	}
}


void T3_int (void) interrupt 14
{
  TMR3CN   &= 0x7F;
  open_loop_10ms_tick++;
  if (ds18_age_ticks < 255) ds18_age_ticks++;
  am2302_timeflg++;
  if(am2302_timeflg>=50){
     am2302_timeflg=0;
	 am2302flg=1;
	 if(fls_flag){
	 	if(LD_flg){
			Pwm_LD(0);
			LD_flg=0;
		}else{
			Pwm_LD(pwm_ld_data);
			LD_flg=1;
		}
	}
	 
  }
  if(Clamp_flag){
	 CLAMP=1;
	 Clamp_flag=0;

  }else{
	 CLAMP=0;
  }

}





























