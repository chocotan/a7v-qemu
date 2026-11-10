#ifndef A7M5_DISPLAY_FIELDS_H
#define A7M5_DISPLAY_FIELDS_H
#define DC_FIELD_BYTES 0x510u
struct dc_field_bank { unsigned char value[DC_FIELD_BYTES],known[DC_FIELD_BYTES]; };
struct dc_fields {
    struct dc_field_bank bank[2],expected;
    unsigned active,revision,pending;
};
struct dc_field_tx { unsigned active,revision,prepared; };
int dc_fields_owned(unsigned command);
int dc_fields_stage(struct dc_fields *,unsigned command,const unsigned char *,unsigned bytes,struct dc_field_tx *);
int dc_fields_commit(struct dc_fields *,const struct dc_field_tx *);
int dc_fields_verify(const struct dc_fields *,const struct dc_field_tx *);
int dc_fields_finish(struct dc_fields *,const struct dc_field_tx *,int rollback);
#endif
