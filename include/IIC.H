

extern void write_data(unsigned char chip, unsigned int wordadr, uchar *dat, unsigned char number);
extern void read_data(unsigned char chip, unsigned int wordadr, uchar *dat, unsigned char number);
extern void init_smbus(void);


extern volatile bit eeprom_last_ok;
