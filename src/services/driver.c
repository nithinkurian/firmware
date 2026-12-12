/*
 * The lifecycle checks shared by every driver (driver.h): each function checks the state,
 * calls the driver's operation and moves to the next state. The drivers themselves only do
 * the hardware work.
 *
 * Docs: src/services/drivers.md; src/services/include/driver.h (states and rules).
 */
#include "driver.h"
#include <stddef.h>

static bool valid(const driver_t *drv)
{
	return (drv != NULL) && (drv->ops != NULL);
}

driver_status_t driver_init(driver_t *drv, const void *config)
{
	if(!valid(drv))
	{
		return DRIVER_ERR_PARAM;
	}
	if(drv->state != DRIVER_UNINIT)
	{
		return DRIVER_ERR_STATE;
	}
	driver_status_t status = (drv->ops->init != NULL) ? drv->ops->init(drv, config) : DRIVER_OK;
	drv->state = (status == DRIVER_OK) ? DRIVER_READY : DRIVER_ERROR;
	return status;
}

driver_status_t driver_start(driver_t *drv)
{
	if(!valid(drv))
	{
		return DRIVER_ERR_PARAM;
	}
	if(drv->state != DRIVER_READY)
	{
		return DRIVER_ERR_STATE;
	}
	driver_status_t status = (drv->ops->start != NULL) ? drv->ops->start(drv) : DRIVER_OK;
	drv->state = (status == DRIVER_OK) ? DRIVER_RUNNING : DRIVER_ERROR;
	return status;
}

driver_status_t driver_read(driver_t *drv, void *buffer, uint32_t length, uint32_t *done)
{
	uint32_t moved = 0;
	driver_status_t status;
	if(!valid(drv) || ((buffer == NULL) && (length > 0U)))
	{
		status = DRIVER_ERR_PARAM;
	}
	else if(drv->state != DRIVER_RUNNING)
	{
		status = DRIVER_ERR_STATE;
	}
	else if(drv->ops->read == NULL)
	{
		status = DRIVER_ERR_UNSUPPORTED;
	}
	else
	{
		status = drv->ops->read(drv, buffer, length, &moved);
	}
	if(done != NULL)
	{
		*done = moved;
	}
	return status;
}

driver_status_t driver_write(driver_t *drv, const void *buffer, uint32_t length, uint32_t *done)
{
	uint32_t moved = 0;
	driver_status_t status;
	if(!valid(drv) || ((buffer == NULL) && (length > 0U)))
	{
		status = DRIVER_ERR_PARAM;
	}
	else if(drv->state != DRIVER_RUNNING)
	{
		status = DRIVER_ERR_STATE;
	}
	else if(drv->ops->write == NULL)
	{
		status = DRIVER_ERR_UNSUPPORTED;
	}
	else
	{
		status = drv->ops->write(drv, buffer, length, &moved);
	}
	if(done != NULL)
	{
		*done = moved;
	}
	return status;
}

driver_status_t driver_ioctl(driver_t *drv, uint32_t request, void *arg)
{
	if(!valid(drv))
	{
		return DRIVER_ERR_PARAM;
	}
	if((drv->state != DRIVER_READY) && (drv->state != DRIVER_RUNNING))
	{
		return DRIVER_ERR_STATE;
	}
	if(drv->ops->ioctl == NULL)
	{
		return DRIVER_ERR_UNSUPPORTED;
	}
	return drv->ops->ioctl(drv, request, arg);
}

driver_status_t driver_stop(driver_t *drv)
{
	if(!valid(drv))
	{
		return DRIVER_ERR_PARAM;
	}
	if(drv->state != DRIVER_RUNNING)
	{
		return DRIVER_ERR_STATE;
	}
	//READY first, so no new read or write starts while the driver shuts the hardware down
	drv->state = DRIVER_READY;
	driver_status_t status = (drv->ops->stop != NULL) ? drv->ops->stop(drv) : DRIVER_OK;
	if(status != DRIVER_OK)
	{
		drv->state = DRIVER_ERROR;
	}
	return status;
}

driver_status_t driver_deinit(driver_t *drv)
{
	if(!valid(drv))
	{
		return DRIVER_ERR_PARAM;
	}
	if(drv->state == DRIVER_UNINIT)
	{
		return DRIVER_ERR_STATE;
	}
	driver_status_t status = DRIVER_OK;
	if(drv->state == DRIVER_RUNNING)
	{
		status = driver_stop(drv);
	}
	if(drv->ops->deinit != NULL)
	{
		driver_status_t deinit_status = drv->ops->deinit(drv);
		if(status == DRIVER_OK)
		{
			status = deinit_status;
		}
	}
	drv->state = DRIVER_UNINIT;
	return status;
}

bool driver_is_running(const driver_t *drv)
{
	return (drv != NULL) && (drv->state == DRIVER_RUNNING);
}

const char *driver_state_name(driver_state_t state)
{
	switch(state)
	{
		case DRIVER_UNINIT:  return "UNINIT";
		case DRIVER_READY:   return "READY";
		case DRIVER_RUNNING: return "RUNNING";
		case DRIVER_ERROR:   return "ERROR";
		default:             return "?";
	}
}

const char *driver_status_name(driver_status_t status)
{
	switch(status)
	{
		case DRIVER_OK:              return "OK";
		case DRIVER_ERR_PARAM:       return "ERR_PARAM";
		case DRIVER_ERR_STATE:       return "ERR_STATE";
		case DRIVER_ERR_UNSUPPORTED: return "ERR_UNSUPPORTED";
		case DRIVER_ERR_BUSY:        return "ERR_BUSY";
		case DRIVER_ERR_TIMEOUT:     return "ERR_TIMEOUT";
		case DRIVER_ERR_HW:          return "ERR_HW";
		default:                     return "?";
	}
}
