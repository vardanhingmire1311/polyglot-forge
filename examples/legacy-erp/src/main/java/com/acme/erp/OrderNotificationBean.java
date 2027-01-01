package com.acme.erp;

import javax.ejb.MessageDriven;
import javax.jms.Message;
import javax.jms.MessageListener;

@MessageDriven
public class OrderNotificationBean implements MessageListener {
    public void onMessage(Message message) {
        // Legacy JMS consumer. The migrated listener preserves the hand-off point.
    }
}
